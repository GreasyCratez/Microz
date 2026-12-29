// microz_engine.h - the Microz sound: a monophonic analogue-style guitar / bass synthesizer pedal. SPDX-License-Identifier: MIT
//
//   in (L+R) -> Gain -> preamp --+-- GUITAR: the preamp itself
//                                +-- tracker (band-limited copy, Schmitt trigger on a peak follower)
//                                |      +-- SUB: flip-flop on every cycle, one octave down (PolyBLEP)
//                                |      +-- OCTAVE: full-wave rectifier, one octave up, a touch of soft clipping
//                                +-- SQUARE: hard clipper (4x oversampled + ADAA), its level follows the playing
//   voice mix -> ATTACK DELAY (a fade-in that restarts on each new note) -> 3-pole resonant low-pass, swept from
//   START to STOP at RATE when the TRIGGER (input level) or the tempo grid fires -> soft limiter -> width (mono safe)
//   + DRY (the untouched stereo input) -> LEVEL.   Engage off = a bit-exact copy of the input.
//
// Realtime: fixed memory, no allocation; transcendental functions only on control ticks (every 16 samples).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mcr {

struct Settings
{
    float levelDb = 0.0f;
    float trigger = 6.0f, sub = 7.0f, guitar = 3.0f, octave = 0.0f, square = 6.0f;   // sliders 0..10
    float attack = 0.0f, reso = 6.0f, start = 8.0f, stop = 3.0f, rate = 5.0f;
    bool engage = true;
    int voicing = 0;            // 0 Guitar, 1 Bass
    float gainDb = 0.0f;
    int tracking = 1;           // 0 Raw, 1 Clean
    int retrig = 0;             // 0 Off, 1/4, 1/8, 1/8T, 1/16
    float dry = 0.0f;           // 0..10
    float width = 0.0f;         // 0..100
    int curve = 0;              // 0 RC, 1 Linear
    bool bend = false;
    float starve = 0, divide = 0, leak = 0, finger = 0, bleed = 0, cold = 0;    // 0..10
    int diode = 0;              // 0 Si, 1 Ge, 2 LED
};

struct Clock                     // the host's transport at the first frame of the block
{
    bool tempoValid = false, playing = false, ppqValid = false;
    double bpm = 120.0, ppq = 0.0;
};

inline float startStopHz(float slider, int voicing)
{
    const float lo = voicing ? 45.0f : 90.0f, hi = voicing ? 3000.0f : 6000.0f;
    return lo * std::pow(hi / lo, std::min(1.0f, std::max(0.0f, slider * 0.1f)));
}
inline float sweepSeconds(float rate) { return 3.0f * std::pow(0.02f / 3.0f, std::min(1.0f, std::max(0.0f, rate * 0.1f))); }
inline float attackSeconds(float a) { const float s = std::min(1.0f, std::max(0.0f, a * 0.1f)); return s <= 0.0f ? 0.0f : 0.002f + 1.5f * std::pow(s, 2.2f); }
inline float triggerThreshold(float t) { return std::pow(10.0f, (-8.0f - 4.4f * std::min(10.0f, std::max(0.0f, t))) / 20.0f); }
inline double divisionQuarters(int r) { static const double q[5] = { 0.0, 1.0, 0.5, 1.0 / 3.0, 0.25 }; return q[r < 0 ? 0 : (r > 4 ? 4 : r)]; }

// --- small parts ----------------------------------------------------------------------------------------------------
struct OnePole
{
    float z = 0.0f, k = 0.0f;
    void hz(float f, float fs) { k = 1.0f - std::exp(-6.2831853f * f / fs); }
    float lp(float x) { z += k * (x - z); return z; }
    float hp(float x) { return x - lp(x); }
    void clear() { z = 0.0f; }
};

struct Svf                        // trapezoidal state-variable filter (Simper)
{
    float s1 = 0.0f, s2 = 0.0f, a1 = 0, a2 = 0, a3 = 0;
    void set(float g, float k) { a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    float lp(float x) { const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2; return v2; }
    void clear() { s1 = s2 = 0.0f; }
};

struct Adaa                       // first-order antiderivative anti-aliasing for a memoryless curve
{
    double x1 = 0.0, F1 = 0.0;
    template <class Fn, class Anti> float run(double x, Fn f, Anti F)
    {
        const double Fx = F(x), d = x - x1;
        const float y = (float)(std::fabs(d) > 1e-5 ? (Fx - F1) / d : f(0.5 * (x + x1)));
        x1 = x; F1 = Fx;
        return y;
    }
    void clear() { x1 = F1 = 0.0; }
};

static constexpr int kOsTaps = 33, kOsDelay = 8;           // 33 taps up + 33 down at 4x = 8 samples of delay

struct Oversampler4
{
    float h[kOsTaps] = {};
    float up[9] = {}, down[kOsTaps * 2] = {};
    int w = 0;
    void design()
    {
        double sum = 0.0;
        for (int i = 0; i < kOsTaps; ++i)
        {
            const double m = i - (kOsTaps - 1) * 0.5, fc = 0.112;       // of the 4x rate
            const double s = m == 0.0 ? 2.0 * fc : std::sin(2.0 * 3.141592653589793 * fc * m) / (3.141592653589793 * m);
            const double win = 0.42 - 0.5 * std::cos(2.0 * 3.141592653589793 * i / (kOsTaps - 1)) + 0.08 * std::cos(4.0 * 3.141592653589793 * i / (kOsTaps - 1));
            h[i] = (float)(s * win);
            sum += s * win;
        }
        for (float& v : h) v = (float)(v / sum);
    }
    void clear() { for (float& v : up) v = 0.0f; for (float& v : down) v = 0.0f; w = 0; }
    void upsample(float x, float out[4])
    {
        for (int k = 8; k > 0; --k) up[k] = up[k - 1];
        up[0] = x;
        for (int p = 0; p < 4; ++p)
        {
            float a = 0.0f;
            for (int k = 0, i = p; i < kOsTaps; ++k, i += 4) a += h[i] * up[k];
            out[p] = 4.0f * a;
        }
    }
    float downsample(const float in[4])
    {
        float y = 0.0f;
        for (int p = 0; p < 4; ++p)
        {
            down[w] = down[w + kOsTaps] = in[p];
            if (p == 0)                                          // take the sample on the first phase: whole delay
            {
                const float* d = down + w + 1;                   // oldest .. newest
                for (int i = 0; i < kOsTaps; ++i) y += h[i] * d[i];
            }
            if (++w >= kOsTaps) w = 0;
        }
        return y;
    }
};

struct Delay8                     // the other voices wait as long as the oversampled square
{
    float b[kOsDelay] = {};
    int i = 0;
    float run(float x) { const float y = b[i]; b[i] = x; if (++i >= kOsDelay) i = 0; return y; }
    void clear() { for (float& v : b) v = 0.0f; i = 0; }
};

struct Rng
{
    uint32_t s = 0x1234567u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) * (1.0f / 16777216.0f); }
};

class Engine
{
public:
    // read by the tests
    int fires = 0, onsets = 0, edges = 0;
    float cutoffNow() const { return fcNow_; }
    float trackedHz() const { return f0_; }

    void prepare(double sampleRate)
    {
        fs_ = sampleRate > 1000.0 ? (float)sampleRate : 48000.0f;
        os_.design();
        const float wl = std::max(64.0f, fs_ * 0.0071f);
        apLen_ = std::min((int)kApMax - 1, (int)wl);
        reset();
    }

    void reset()
    {
        os_.clear(); dSub_.clear(); dOct_.clear(); dGtr_.clear();
        hpIn_.clear(); trkHp_.clear(); trkLp_.clear(); trkLp2_.clear(); subLp_.clear(); subDc_.clear(); octDc1_.clear(); octDc2_.clear();
        sqHp_.clear(); sqDc_.clear(); sideHp_.clear(); gateLp_.clear();
        svf_.clear(); lp3_ = 0.0f; lim_.clear(); rect_.clear(); clip_.clear();
        env_ = envT_ = onFast_ = onSlow_ = 0.0f;
        peakP_ = peakN_ = 0.0f; high_ = false; flip_ = 1.0f; yPrev_ = 0.0f; sinceEdge_ = 1e9f; f0_ = 0.0f; subPrev_ = 0.0f;
        trigArmed_ = true; sinceFire_ = 1e9f; sinceOnset_ = 1e9f;
        u_ = -1.0f; swept_ = false; uFrom_ = 0.0f; attP_ = 1.0f; attG_ = 1.0f; ctl_ = 0; gCur_ = -1.0f; gInc_ = 0.0f;
        fcNow_ = 0.0f; fcTrk_ = 0.0f; freePpq_ = 0.0; lastCell_ = -1; lastRetrig_ = 0;
        for (float& v : ap_) v = 0.0f; apW_ = 0;
        smoothed_ = false; wet_ = -1.0f; rng_ = Rng(); crng_ = Rng(); dropLeft_ = 0; leakPh_ = 0.0f; leakEnv_ = 0.0f; wander_ = 0.0f; wanderTo_ = 0.0f;
        skip_ = 0;
        fires = onsets = edges = 0;
    }

    void set(const Settings& s) { s_ = s; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n, const Clock& clk)
    {
        const Settings& s = s_;
        const float fs = fs_;
        const bool bass = s.voicing == 1, clean = s.tracking == 1, bend = s.bend;
        const float wetT = s.engage ? 1.0f : 0.0f;
        if (wet_ < 0.0f) wet_ = wetT;
        const float wetStep = 1.0f / (0.005f * fs);

        // block-rate targets
        auto law = [](float v) { const float x = std::min(1.0f, std::max(0.0f, v * 0.1f)); return std::pow(x, 1.5f); };
        const Levels t = { law(s.sub) * 0.52f, law(s.guitar) * 0.67f, law(s.octave) * 1.0f, law(s.square) * 0.35f,
                           law(s.dry), std::pow(10.0f, s.levelDb / 20.0f), std::pow(10.0f, s.gainDb / 20.0f), s.width * 0.01f };
        if (!smoothed_) { lv_ = t; smoothed_ = true; }
        const float sm = 1.0f - std::exp(-1.0f / (0.006f * fs));

        const float envAtk = coef(0.002f), envRel = coef(0.09f), tAtk = coef(0.001f), tRel = coef(0.025f);
        const float ofA = coef(0.0005f), ofR = coef(0.012f), osA = coef(0.025f), osR = coef(0.12f);
        const float peakDec = std::exp(-1.0f / (0.07f * fs));
        const float thr = triggerThreshold(s.trigger);
        const float attT = attackSeconds(s.attack), attStep = attT > 0.0f ? 1.0f / (attT * fs) : 1.0f;
        const float attFall = coef(0.0015f);
        const float fMin = bass ? 30.0f : 60.0f, fMax = bass ? 420.0f : 760.0f;
        const float hys = clean ? 0.45f : 0.08f;
        const float rawLp = bass ? 420.0f : 1100.0f;
        hpIn_.hz(bass ? 20.0f : 35.0f, fs); trkHp_.hz(bass ? 25.0f : 50.0f, fs); subDc_.hz(18.0f, fs); subLp_.hz(bass ? 650.0f : 1300.0f, fs);
        octDc1_.hz(35.0f, fs); octDc2_.hz(35.0f, fs); sqHp_.hz(bass ? 35.0f : 70.0f, fs); sqDc_.hz(18.0f, fs); sideHp_.hz(260.0f, fs); gateLp_.hz(60.0f, fs);

        const double q = divisionQuarters(s.retrig);
        const double bpm = clk.tempoValid && clk.bpm > 20.0 && clk.bpm < 999.0 ? clk.bpm : 120.0;
        const double ppqStep = bpm / 60.0 / (double)fs;
        double ppq = clk.playing && clk.ppqValid ? clk.ppq : freePpq_;
        if (s.retrig != lastRetrig_) { lastRetrig_ = s.retrig; lastCell_ = -(1LL << 60); }

        for (int i = 0; i < n; ++i)
        {
            const float dryL = inL[i], dryR = inR[i];
            lv_.towards(t, sm);
            const float mono = 0.5f * (dryL + dryR);
            const float x = hpIn_.hp(mono * lv_.gain);
            const float ax = std::fabs(x);

            // --- envelopes ----------------------------------------------------------------------------------------
            env_ += (ax - env_) * (ax > env_ ? envAtk : envRel);
            envT_ += (ax - envT_) * (ax > envT_ ? tAtk : tRel);
            onFast_ += (ax - onFast_) * (ax > onFast_ ? ofA : ofR);
            const float slowBefore = onSlow_;
            onSlow_ += (ax - onSlow_) * (ax > onSlow_ ? osA : osR);
            sinceOnset_ += 1.0f; sinceFire_ += 1.0f;

            // --- a new note ---------------------------------------------------------------------------------------
            bool onset = q <= 0.0 && sinceOnset_ > 0.09f * fs && onFast_ > 0.006f && onFast_ > 2.4f * slowBefore + 0.002f;
            bool fire = false;
            // --- the tempo grid (ours) ------------------------------------------------------------------------------
            if (q > 0.0)
            {
                const long long cell = (long long)std::floor((ppq + 1e-7) / q);
                if (cell != lastCell_) { lastCell_ = cell; fire = true; onset = true; }
            }
            ppq += ppqStep;
            // --- the pedal's trigger: the input level crossing the threshold ------------------------------------
            if (q <= 0.0)
            {
                if (envT_ < thr * 0.7f) trigArmed_ = true;
                if (sinceFire_ > 0.045f * fs && envT_ > thr && (trigArmed_ || onset)) { fire = true; trigArmed_ = false; }
            }
            if (onset) { ++onsets; sinceOnset_ = 0.0f; if (attT > 0.0f) attP_ = 0.0f; if (clean) f0_ = 0.0f; }
            if (fire)
            {
                ++fires; sinceFire_ = 0.0f; swept_ = true;
                u_ = s.start * 0.1f; uFrom_ = u_;
                leakPh_ = 0.0f; leakEnv_ = 1.0f;
            }

            // --- control tick -------------------------------------------------------------------------------------
            if (--ctl_ <= 0)
            {
                ctl_ = 16;
                control(s, clean, rawLp, fMin, fMax);
            }
            gCur_ += gInc_;

            // --- tracker ------------------------------------------------------------------------------------------
            const float y = trkLp2_.lp(trkLp_.lp(trkHp_.hp(x)));
            peakP_ = std::max(y, peakP_ * peakDec);
            peakN_ = std::max(-y, peakN_ * peakDec);
            const float peak = 0.5f * (peakP_ + peakN_);
            sinceEdge_ += 1.0f;
            float blepNow = 0.0f, blepPrev = 0.0f;
            if (!high_ && y > hys * peakP_ && peak > 0.0015f)
            {
                high_ = true;
                ++edges;
                const float th = hys * peakP_;
                const float d = std::min(1.0f, std::max(0.0f, (y - th) / (std::fabs(y - yPrev_) + 1e-12f)));   // how long ago
                const float period = sinceEdge_ - d;
                sinceEdge_ = d;
                const float f = fs / std::max(1.0f, period);
                if (f > fMin * 0.6f && f < fMax * 1.2f)
                {
                    const bool same = f0_ > 0.0f && std::fabs(f - f0_) < 0.25f * f0_;     // the same note as last cycle?
                    f0_ = f0_ <= 0.0f ? f : f0_ + (same ? 0.15f : 0.5f) * (f - f0_);
                }
                bool toggle = true;
                if (bend && s.divide > 0.0f)                      // BENT: the divider misses counts
                {
                    if (skip_ > 0) { --skip_; toggle = false; }
                    else if (crng_.next() < s.divide * 0.07f) skip_ = 1 + (int)(crng_.next() * 2.0f);
                }
                if (toggle)
                {
                    const float h = -2.0f * flip_;                 // the step
                    flip_ = -flip_;
                    blepPrev = h * d * d * 0.5f;
                    blepNow = -h * (1.0f - d) * (1.0f - d) * 0.5f;
                }
            }
            else if (high_ && y < -hys * peakN_) high_ = false;
            yPrev_ = y;

            // --- the voices ---------------------------------------------------------------------------------------
            const float e = env_ * 1.6f;
            const float gate = gateLp_.lp(env_ > 0.0006f ? 1.0f : 0.0f);
            const float amp = std::min(0.75f, e) * gate;
            const float tracking = sinceEdge_ < fs * 0.12f ? 1.0f : 0.0f;
            const float subRaw = subPrev_ + blepPrev;              // one sample late so the step can be smoothed
            subPrev_ = flip_ + blepNow;
            const float sub = subLp_.lp(subDc_.hp(subRaw * tracking)) * amp;

            float yn = peak > 1e-5f ? y / (peak + 0.002f) : 0.0f;
            yn = std::min(1.5f, std::max(-1.5f, yn));
            float rc = rect_.run(yn, [](double v) { return std::fabs(v); }, [](double v) { return 0.5 * v * std::fabs(v); });
            rc = octDc2_.hp(octDc1_.hp(rc));
            rc = rc * (1.35f - 0.35f * std::fabs(rc));             // "a little harmonic distortion"
            const float oct = rc * amp;

            float o4[4];
            os_.upsample(sqHp_.hp(x), o4);
            const int diode = bend ? s.diode : 0;
            for (float& v : o4) v = clipSample(v, diode);
            float sq = sqDc_.hp(os_.downsample(o4)) * amp;
            const float gtr = x;

            float mix = dSub_.run(sub) * lv_.sub + dGtr_.run(gtr) * lv_.guitar + dOct_.run(oct) * lv_.oct + sq * lv_.sq;

            // --- attack delay -------------------------------------------------------------------------------------
            float attTo = 1.0f;
            if (attT > 0.0f)
            {
                attP_ = std::min(1.0f, attP_ + attStep);
                attTo = attP_ * attP_ * (3.0f - 2.0f * attP_);
            }
            attG_ = attTo >= attG_ ? (attT > 0.0f ? attTo : attG_ + (attTo - attG_) * attFall) : attG_ + (attTo - attG_) * attFall;
            mix *= attG_;

            // --- BENT: cold joint ---------------------------------------------------------------------------------
            if (bend && s.cold > 0.0f)
            {
                if (dropLeft_ > 0) { --dropLeft_; dropG_ += (0.0f - dropG_) * 0.02f; }
                else
                {
                    dropG_ += (1.0f - dropG_) * 0.02f;
                    if (crng_.next() < s.cold * 0.6f / fs) dropLeft_ = (int)((0.01f + 0.07f * crng_.next()) * fs);
                }
                mix *= dropG_;
            }

            // --- the 3-pole filter --------------------------------------------------------------------------------
            float g = gCur_;
            if (bend && s.bleed > 0.0f) g *= std::max(0.15f, 1.0f + 0.09f * s.bleed * sq * 2.0f);   // BENT: square into the filter
            const float kq = damp_;
            svf_.set(g, kq);
            float f2 = svf_.lp(mix);
            const float v = (f2 - lp3_) * g / (1.0f + g);
            const float f3 = v + lp3_;
            lp3_ = f3 + v;
            const float lim = lim_.run((double)(f3 * boost_),
                [](double a) { return std::fabs(a) < 1.5 ? a - a * a * a / 6.75 : (a > 0 ? 1.0 : -1.0); },
                [](double a) { const double b = std::fabs(a); return b < 1.5 ? a * a * 0.5 - a * a * a * a / 27.0 : b - 0.5625; });

            // --- width, dry, level, bypass -----------------------------------------------------------------------
            const int rd = (apW_ - apLen_) & (kApMax - 1);
            const float d0 = ap_[rd];
            const float apIn = lim + 0.55f * d0;
            const float apOut = d0 - 0.55f * apIn;
            ap_[apW_] = apIn;
            apW_ = (apW_ + 1) & (kApMax - 1);
            const float side = sideHp_.hp(apOut) * lv_.width * 0.6f;
            const float l = ((lim + side) + dryL * lv_.dry) * lv_.level;
            const float r = ((lim - side) + dryR * lv_.dry) * lv_.level;

            if (wet_ != wetT) wet_ = wetT > wet_ ? std::min(wetT, wet_ + wetStep) : std::max(wetT, wet_ - wetStep);
            if (wet_ >= 1.0f) { outL[i] = l; outR[i] = r; }
            else if (wet_ <= 0.0f) { outL[i] = dryL; outR[i] = dryR; }
            else { outL[i] = dryL + (l - dryL) * wet_; outR[i] = dryR + (r - dryR) * wet_; }
        }
        freePpq_ = ppq;
    }

private:
    struct Levels
    {
        float sub = 0, guitar = 0, oct = 0, sq = 0, dry = 0, level = 1, gain = 1, width = 0;
        void towards(const Levels& t, float k)
        {
            sub += (t.sub - sub) * k; guitar += (t.guitar - guitar) * k; oct += (t.oct - oct) * k; sq += (t.sq - sq) * k;
            dry += (t.dry - dry) * k; level += (t.level - level) * k; gain += (t.gain - gain) * k; width += (t.width - width) * k;
        }
    };

    float coef(float seconds) const { return 1.0f - std::exp(-1.0f / (seconds * fs_)); }

    // the square voice's clipper: hard (Si), and the two bent diode pairs, each with first-order anti-aliasing
    float clipSample(float v, int diode)
    {
        const double x = (double)v * (diode == 2 ? 10.0 : 30.0);
        if (diode == 1)                                            // Ge: soft and lopsided
            return clip_.run(x, [](double a) { return a >= 0 ? a / (1.0 + a) : 0.7 * a / (0.7 - a); },
                             [](double a) { return a >= 0 ? a - std::log(1.0 + a) : -0.7 * a - 0.49 * std::log((0.7 - a) / 0.7); });
        return clip_.run(x, [](double a) { return a > 1.0 ? 1.0 : (a < -1.0 ? -1.0 : a); },
                         [](double a) { const double b = std::fabs(a); return b <= 1.0 ? 0.5 * a * a : b - 0.5; });
    }

    void control(const Settings& s, bool clean, float rawLp, float fMin, float fMax)
    {
        const float fs = fs_, dt = 16.0f / fs;
        // tracker low-pass: fixed (raw) or following the note (clean)
        float fc = rawLp;
        if (clean) fc = f0_ > 0.0f ? std::min(fMax, std::max(fMin * 2.0f, f0_ * 1.5f)) : fMax;
        if (fcTrk_ <= 0.0f) fcTrk_ = fc;
        fcTrk_ += (fc - fcTrk_) * (fc > fcTrk_ ? 0.2f : 0.05f);      // eased, so the phase does not jump and upset the divider
        fc = fcTrk_;
        { const float tg = std::tan(3.14159265f * std::min(fc, fs * 0.4f) / fs); trkLp_.set(tg, 1.414f); }
        trkLp2_.hz(clean ? fc : rawLp * 2.0f, fs);

        // the sweep
        const float b = s.stop * 0.1f, T = sweepSeconds(s.rate);
        if (u_ < 0.0f) u_ = b;
        if (!swept_) u_ += (b - u_) * (1.0f - std::exp(-dt / 0.02f));
        else if (s.curve == 1)
        {
            const float step = std::max(0.02f, std::fabs(b - uFrom_)) * dt / T;
            u_ = u_ < b ? std::min(b, u_ + step) : std::max(b, u_ - step);
        }
        else u_ += (b - u_) * (1.0f - std::exp(-dt * 3.0f / T));

        float u = u_;
        if (s.bend)
        {
            if (s.leak > 0.0f)                                      // a leaky capacitor: the sweep bounces
            {
                leakPh_ += dt * 7.0f;
                if (leakPh_ > 1.0f) leakPh_ -= 1.0f;
                leakEnv_ *= std::exp(-dt / 0.6f);
                u += std::sin(6.2831853f * leakPh_) * s.leak * 0.035f * (0.15f + leakEnv_);
            }
            if (s.finger > 0.0f)                                    // a finger on the control voltage
            {
                if (rng_.next() < dt * 14.0f) wanderTo_ = rng_.next() * 2.0f - 1.0f;
                wander_ += (wanderTo_ - wander_) * (1.0f - std::exp(-dt / 0.03f));
                u += wander_ * s.finger * 0.03f * std::min(1.0f, env_ * 6.0f);
            }
            if (s.starve > 0.0f) u -= s.starve * 0.06f * std::min(1.0f, env_ * 4.0f);
        }
        const float lo = s.voicing ? 45.0f : 90.0f, hi = s.voicing ? 3000.0f : 6000.0f;
        float f = lo * std::pow(hi / lo, std::min(1.05f, std::max(-0.05f, u)));
        f = std::min(f, fs * 0.45f);
        fcNow_ = f;
        const float gT = std::tan(3.14159265f * f / fs);
        if (gCur_ < 0.0f) gCur_ = gT;
        gInc_ = (gT - gCur_) * (1.0f / 16.0f) * 0.55f;              // ramped: no zipper, no click on a fire
        const float r = std::min(1.0f, std::max(0.0f, s.reso * 0.1f));
        damp_ = 1.0f / (0.62f + 7.4f * r * r);                      // bounded: never self-oscillates
        boost_ = 1.0f + 0.3f * r;
    }

    Settings s_;
    float fs_ = 48000.0f;
    Levels lv_;
    bool smoothed_ = false;
    Oversampler4 os_;
    Delay8 dSub_, dOct_, dGtr_;
    OnePole hpIn_, trkHp_, trkLp2_, subLp_, subDc_, octDc1_, octDc2_, sqHp_, sqDc_, sideHp_, gateLp_;
    Svf svf_, trkLp_;
    float lp3_ = 0.0f, damp_ = 1.0f, boost_ = 1.0f, gCur_ = -1.0f, gInc_ = 0.0f, fcNow_ = 0.0f, fcTrk_ = 0.0f;
    Adaa lim_, rect_, clip_;
    float env_ = 0, envT_ = 0, onFast_ = 0, onSlow_ = 0;
    float peakP_ = 0, peakN_ = 0, flip_ = 1.0f, yPrev_ = 0, sinceEdge_ = 1e9f, f0_ = 0, subPrev_ = 0;
    bool high_ = false, trigArmed_ = true, swept_ = false;
    float sinceFire_ = 1e9f, sinceOnset_ = 1e9f, u_ = -1.0f, uFrom_ = 0.0f, attP_ = 1.0f, attG_ = 1.0f, wet_ = -1.0f;
    int ctl_ = 0;
    double freePpq_ = 0.0;
    long long lastCell_ = -1;
    int lastRetrig_ = 0;
    static constexpr int kApMax = 2048;
    float ap_[kApMax] = {};
    int apW_ = 0, apLen_ = 340;
    Rng rng_, crng_;
    int dropLeft_ = 0, skip_ = 0;
    float dropG_ = 1.0f, leakPh_ = 0.0f, leakEnv_ = 0.0f, wander_ = 0.0f, wanderTo_ = 0.0f;
};

}  // namespace mcr
