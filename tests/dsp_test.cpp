// dsp_test.cpp - Microz engine tests (drives src/microz_engine.h directly). Exit code 0 = all passed.
// SPDX-License-Identifier: MIT
#include "microz_engine.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

using namespace mcr;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

constexpr double PI = 3.14159265358979323846;
static float FS = 48000.0f;

struct Out { std::vector<float> l, r, fc; std::vector<int> fires; };

template <class Gen> static Out run(Engine& e, const Settings& s, double seconds, Gen gen, int block = 128, const Clock* clk = nullptr)
{
    Out o;
    const int n = (int)(seconds * FS);
    std::vector<float> iL((size_t)block), iR((size_t)block), a((size_t)block), b((size_t)block);
    e.set(s);
    Clock c; if (clk) c = *clk;
    for (int done = 0; done < n; done += block)
    {
        const int m = std::min(block, n - done);
        for (int i = 0; i < m; ++i) { iL[(size_t)i] = gen(done + i); iR[(size_t)i] = iL[(size_t)i]; }
        e.process(iL.data(), iR.data(), a.data(), b.data(), m, c);
        if (clk && c.playing) c.ppq += m * c.bpm / 60.0 / FS;
        o.l.insert(o.l.end(), a.begin(), a.begin() + m);
        o.r.insert(o.r.end(), b.begin(), b.begin() + m);
        o.fc.push_back(e.cutoffNow());
        o.fires.push_back(e.fires);
    }
    return o;
}
static std::unique_ptr<Engine> fresh() { std::unique_ptr<Engine> e(new Engine()); e->prepare(FS); return e; }

static Settings plain()   // guitar voice only, filter wide open and still
{
    Settings s;
    s.sub = 0; s.guitar = 7; s.octave = 0; s.square = 0; s.attack = 0; s.reso = 0; s.start = 10; s.stop = 10; s.rate = 5; s.trigger = 6;
    return s;
}

// amplitude of one frequency (Hann window)
static double tone(const std::vector<float>& v, int from, int len, double hz)
{
    std::complex<double> acc = 0, w = std::polar(1.0, -2 * PI * hz / FS), ph = 1;
    double ws = 0;
    for (int i = 0; i < len; ++i) { const double h = 0.5 - 0.5 * std::cos(2 * PI * i / len); acc += h * (double)v[(size_t)(from + i)] * ph; ph *= w; ws += h; }
    return 2.0 * std::abs(acc) / ws;
}
static double dominant(const std::vector<float>& v, int from, int len, double lo, double hi)
{
    double best = lo, bv = -1;
    for (double f = lo; f <= hi; f *= 1.004) { const double a = tone(v, from, len, f); if (a > bv) { bv = a; best = f; } }
    return best;
}
static double rms(const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += (double)v[(size_t)i] * v[(size_t)i]; return std::sqrt(s / std::max(1, b - a)); }

// a plucked-string-like note: harmonics with a strong second one, decaying
static float pluck(double t, double f, double tau, float amp)
{
    if (t < 0) return 0.0f;
    static const double h[6] = { 1.0, 0.8, 0.45, 0.3, 0.18, 0.1 };
    double v = 0;
    for (int k = 0; k < 6; ++k) if (f * (k + 1) < FS * 0.45) v += h[k] * std::sin(2 * PI * f * (k + 1) * t) * std::exp(-t * (1 + k * 0.6) / tau);
    return (float)(amp * 0.4 * v * std::min(1.0, t / 0.002));
}

static void tracking()
{
    std::printf("tracking: note, voicing, sub Hz, octave Hz, cycles to lock (Clean)\n");
    const double notes[] = { 41.2, 55, 73.4, 82.4, 110, 146.8, 196, 246.9, 329.6, 440, 523.3, 660 };
    double worst = 0;
    for (double f : notes)
    {
        const int voice = f < 70 ? 1 : (f > 400 ? 0 : (f < 150 ? 1 : 0));
        Settings s = plain(); s.voicing = voice; s.guitar = 0; s.sub = 9;
        auto e = fresh();
        auto gen = [f](int i) { return pluck(i / FS, f, 3.0, 0.35f); };
        Out a = run(*e, s, 1.2, gen);
        const double fs_ = dominant(a.l, (int)(0.3 * FS), (int)(0.6 * FS), f / 4.3, f * 2.2);
        s.sub = 0; s.octave = 9;
        auto e2 = fresh();
        Out b = run(*e2, s, 1.2, gen);
        const double fo = dominant(b.l, (int)(0.3 * FS), (int)(0.6 * FS), f * 0.45, f * 4.4);
        // lock: first moment after which every sub period is within 4 % of 2/f
        std::vector<int> up;
        double prev = 0;
        for (int i = 0; i < (int)(0.8 * FS); ++i) { if (prev <= 0 && a.l[(size_t)i] > 0 && std::fabs(a.l[(size_t)i]) >= 0) up.push_back(i); prev = a.l[(size_t)i]; }
        const double want = 2.0 * FS / f;
        int lock = -1;
        for (size_t k = up.size(); k-- > 1;)
        {
            if (std::fabs((up[k] - up[k - 1]) - want) > want * 0.04) break;
            lock = up[k - 1];
        }
        const double cyc = lock < 0 ? -1 : lock * f / FS;
        std::printf("  %6.1f %-6s %7.1f %7.1f %5.1f\n", f, voice ? "bass" : "guitar", fs_, fo, cyc);
        CHECK(std::fabs(fs_ / (f / 2) - 1) < 0.015, "sub at %.1f Hz is %.1f, want %.1f", f, fs_, f / 2);
        CHECK(std::fabs(fo / (f * 2) - 1) < 0.015, "octave at %.1f Hz is %.1f, want %.1f", f, fo, f * 2);
        CHECK(lock >= 0 && cyc < 12.0, "sub lock at %.1f Hz: %.1f cycles", f, cyc);
        worst = std::max(worst, cyc);
    }
    std::printf("  worst lock %.1f cycles of the played note\n", worst);
    // a decaying single note must never jump an octave
    const double ns[] = { 55, 98, 196, 392 };
    for (int trk = 1; trk >= 0; --trk)
    {
        int bad = 0, all = 0;
        for (double f : ns)
        {
            Settings s = plain(); s.voicing = f < 120; s.guitar = 0; s.sub = 9; s.tracking = trk;
            auto e = fresh();
            Out a = run(*e, s, 3.0, [f](int i) { return pluck(i / FS, f, 1.0, 0.4f); });
            for (double t = 0.1; t < 2.4; t += 0.1)
            {
                const double d = dominant(a.l, (int)(t * FS), (int)(0.15 * FS), f * 0.2, f * 2.2);
                if (rms(a.l, (int)(t * FS), (int)((t + 0.15) * FS)) < 1e-3) continue;
                ++all;
                if (std::fabs(d / (f / 2) - 1) > 0.05) ++bad;
            }
        }
        std::printf("  decaying notes, %s: %d of %d windows at a wrong pitch\n", trk ? "Clean" : "Raw", bad, all);
        if (trk) CHECK(bad == 0, "Clean tracking jumped in %d windows", bad);
    }
}

static double timeTo(const std::vector<float>& fc, const std::vector<int>& fires, double from, double to, double share, int block)
{
    size_t f = 0;
    while (f < fires.size() && fires[f] == 0) ++f;
    for (size_t i = f + 2; i < fc.size(); ++i)
        if (std::log(fc[i] / from) / std::log(to / from) >= share) return (i - f) * block / (double)FS;
    return -1;
}

static void sweeps()
{
    std::printf("sweep: start, stop, rate -> from Hz, to Hz, 95 %% time (set)\n");
    const float cases[][3] = { { 8, 3, 5 }, { 2, 9, 5 }, { 10, 0, 0 }, { 0, 10, 10 }, { 7, 4, 2 }, { 3, 8, 8 }, { 5, 5, 5 } };
    for (auto& c : cases)
        for (int curve = 0; curve < 2; ++curve)
        {
            Settings s = plain(); s.start = c[0]; s.stop = c[1]; s.rate = c[2]; s.curve = curve;
            auto e = fresh();
            run(*e, s, 0.5, [](int) { return 0.0f; }, 16);
            Out a = run(*e, s, 7.0, [](int i) { return 0.3f * (float)std::sin(2 * PI * 220 * i / FS); }, 16);
            const double from = startStopHz(c[0], 0), to = startStopHz(c[1], 0), T = sweepSeconds(c[2]);
            size_t f0i = 0;
            while (f0i < a.fires.size() && a.fires[f0i] == 0) ++f0i;
            double peakFc = a.fc.back();
            for (size_t i = f0i; i < a.fc.size() && (i - f0i) * 16 < 0.006 * FS; ++i) if (std::fabs(std::log(a.fc[i] / from)) < std::fabs(std::log(peakFc / from))) peakFc = a.fc[i];
            const double end = a.fc.back();
            if (c[0] == c[1]) { std::printf("  %2.0f %2.0f %2.0f %s: fixed at %.0f Hz\n", c[0], c[1], c[2], curve ? "lin" : "rc ", end); CHECK(std::fabs(end / from - 1) < 0.01, "equal start/stop moved"); continue; }
            const double t = timeTo(a.fc, a.fires, from, to, 0.95, 16);
            std::printf("  %2.0f %2.0f %2.0f %s: %6.0f -> %6.0f Hz  %.3f s (%.3f)\n", c[0], c[1], c[2], curve ? "lin" : "rc ", peakFc, end, t, T);
            CHECK(std::fabs(peakFc / from - 1) < (T < 0.05 ? 0.35 : 0.08), "sweep starts at %.0f, want %.0f", peakFc, from);
            CHECK(std::fabs(end / to - 1) < 0.06, "sweep ends at %.0f, want %.0f", end, to);
            CHECK(t > 0 && std::fabs(t - T * (curve ? 0.95 : 1.0)) < 0.12 * T + 0.004, "sweep time %.3f, want %.3f", t, T);
        }
    std::printf("  bass range: %.0f .. %.0f Hz, guitar %.0f .. %.0f Hz\n", startStopHz(0, 1), startStopHz(10, 1), startStopHz(0, 0), startStopHz(10, 0));
}

static double gainAt(const Settings& s, double hz, float amp = 0.02f)
{
    auto e = fresh();
    Out a = run(*e, s, 0.6, [hz, amp](int i) { return amp * (float)std::sin(2 * PI * hz * i / FS); });
    return 20 * std::log10(tone(a.l, (int)(0.3 * FS), (int)(0.25 * FS), hz) / amp + 1e-12);
}

static void filter()
{
    Settings s = plain(); s.guitar = 10; s.start = s.stop = 4.0f;
    const double fc = startStopHz(4, 0);
    const double low = gainAt(s, 100);
    std::printf("filter at %.0f Hz (guitar voice at 10): low gain %.1f dB\n", fc, low);
    for (float r : { 0.0f, 5.0f, 8.0f, 10.0f })
    {
        s.reso = r;
        double best = -200, bf = 0;
        for (double f = fc * 0.6; f < fc * 1.5; f *= 1.04) { const double g = gainAt(s, f); if (g > best) { best = g; bf = f; } }
        std::printf("  resonance %2.0f: peak %+.1f dB over the low end at %.0f Hz\n", r, best - gainAt(s, 100), bf);
        CHECK(best - gainAt(s, 100) < 24.0, "resonance runs wild");
        if (r == 10) CHECK(best - gainAt(s, 100) > 12.0, "resonance too weak");
    }
    s.reso = 0;
    const double slope = gainAt(s, fc * 4, 0.3f) - gainAt(s, fc * 8, 0.3f);
    std::printf("  slope 2 to 3 octaves above: %.1f dB per octave (3 poles = 18)\n", slope);
    CHECK(slope > 15.0 && slope < 24.0, "slope %.1f", slope);
}

static void attackTimes()
{
    std::printf("attack delay: slider -> set time, time to 90 %% of full\n");
    for (float a : { 0.0f, 3.0f, 5.0f, 8.0f, 10.0f })
    {
        Settings s = plain(); s.attack = a;
        auto e = fresh();
        auto gen = [](int i) { return i < 4800 ? 0.0f : 0.25f * (float)std::sin(2 * PI * 440 * (i - 4800) / FS); };
        Out o = run(*e, s, 2.6, gen);
        const double full = rms(o.l, (int)(2.3 * FS), (int)(2.5 * FS));
        double t = -1;
        for (int i = 4800; i + 240 < (int)o.l.size(); i += 48) if (rms(o.l, i, i + 240) > 0.9 * full) { t = (i - 4800) / FS; break; }
        std::printf("  %2.0f: %.3f s, %.3f s\n", a, attackSeconds(a), t);
        CHECK(t >= 0 && std::fabs(t - 0.8 * attackSeconds(a)) < 0.2 * attackSeconds(a) + 0.02, "attack %.0f", a);
    }
}

static void trigger()
{
    std::printf("trigger: slider -> smallest input peak that fires\n");
    for (float t : { 0.0f, 3.0f, 6.0f, 10.0f })
    {
        double found = 0;
        for (double db = -70; db <= 0; db += 1)
        {
            Settings s = plain(); s.trigger = t;
            auto e = fresh();
            const float a = (float)std::pow(10.0, db / 20);
            run(*e, s, 0.3, [a](int i) { return a * (float)std::sin(2 * PI * 440 * i / FS); });
            if (e->fires > 0) { found = db; break; }
        }
        std::printf("  %2.0f: %.0f dBFS (threshold %.0f)\n", t, found, 20 * std::log10(triggerThreshold(t)));
        CHECK(std::fabs(found - 20 * std::log10(triggerThreshold(t))) < 6.0, "trigger %.0f", t);
    }
    Settings s = plain(); s.trigger = 6;
    for (double gap : { 0.06, 0.125, 0.25, 0.5 })
    {
        auto e = fresh();
        run(*e, s, gap * 8, [gap](int i) { return pluck(std::fmod(i / (double)FS, gap), 196, 0.03, 0.6f); });
        std::printf("  8 notes %.0f ms apart: %d sweeps, %d new notes\n", gap * 1000, e->fires, e->onsets);
        if (gap >= 0.12) CHECK(e->fires == 8, "retrigger at %.3f: %d", gap, e->fires);
    }
    auto e = fresh();
    run(*e, s, 2.0, [](int i) { return 0.3f * (float)std::sin(2 * PI * 196 * i / FS); });
    CHECK(e->fires == 1, "a held note fired %d times", e->fires);
    // the MPC grid
    for (int r = 1; r <= 4; ++r)
    {
        Settings g = plain(); g.retrig = r;
        Clock c; c.tempoValid = c.playing = c.ppqValid = true; c.bpm = 120; c.ppq = 0;
        auto e2 = fresh();
        run(*e2, g, 4.0, [](int i) { return 0.2f * (float)std::sin(2 * PI * 196 * i / FS); }, 128, &c);
        const int want = (int)std::floor(8.0 / divisionQuarters(r) - 1e-6) + 1;
        std::printf("  grid %d at 120 BPM, 4 s: %d sweeps (%d)\n", r, e2->fires, want);
        CHECK(e2->fires == want, "grid %d", r);
    }
}

static void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> w = std::polar(1.0, -2 * PI / len);
        for (size_t i = 0; i < n; i += len) { std::complex<double> x = 1; for (size_t j = 0; j < len / 2; ++j, x *= w) { const auto u = a[i + j], v = a[i + j + len / 2] * x; a[i + j] = u + v; a[i + j + len / 2] = u - v; } }
    }
}
// strongest component that is no harmonic of f0, against the fundamental, between lo and hi Hz
static double aliasDb(const std::vector<float>& v, int from, double f0, double lo, double hi)
{
    const int N = 32768;
    std::vector<std::complex<double>> a((size_t)N);
    for (int i = 0; i < N; ++i)
    {
        const double x = 2 * PI * i / N;
        const double w = 0.35875 - 0.48829 * std::cos(x) + 0.14128 * std::cos(2 * x) - 0.01168 * std::cos(3 * x);   // Blackman-Harris
        a[(size_t)i] = w * v[(size_t)(from + i)];
    }
    fft(a);
    double fund = 0, worst = 0;
    for (int k = 1; k < N / 2; ++k)
    {
        const double f = k * (double)FS / N, m = std::abs(a[(size_t)k]);
        if (std::fabs(f - f0) < 8) fund = std::max(fund, m);
        const double near = std::fabs(f - f0 * std::floor(f / f0 + 0.5));
        if (near > 8 && f > lo && f < hi) worst = std::max(worst, m);
    }
    return 20 * std::log10(worst / fund + 1e-12);
}
static void aliasing()
{
    for (double f : { 1000.7, 3000.3 })
    {
        Settings s = plain(); s.guitar = 0; s.square = 10;
        auto e = fresh();
        Out a = run(*e, s, 1.5, [f](int i) { return 0.25f * (float)std::sin(2 * PI * f * i / FS); });
        const double low = aliasDb(a.l, (int)(0.5 * FS), f, 30, 6000), all = aliasDb(a.l, (int)(0.5 * FS), f, 30, 20000);
        std::printf("square at %.0f Hz: worst alias %.1f dB under 6 kHz, %.1f dB under 20 kHz (re the fundamental)\n", f, low, all);
        CHECK(low < -45.0 && all < -45.0, "aliasing at %.0f", f);
    }
}

static void clicks()
{
    auto tonegen = [](int i) { return 0.25f * (float)std::sin(2 * PI * 150 * i / FS); };
    auto jump = [](const std::vector<float>& v, int a) { double m = 0; for (size_t i = (size_t)a; i + 1 < v.size(); ++i) m = std::max(m, (double)std::fabs(v[i + 1] - 2 * v[i] + v[i - 1])); return m; };
    for (float att : { 0.0f, 4.0f })
    {
        Settings s = plain(); s.sub = 6; s.square = 4; s.reso = 8; s.start = 9; s.stop = 3; s.attack = att;
        Settings open = s; open.stop = s.start;
        auto e = fresh(); Out a = run(*e, open, 3.0, tonegen);
        s.retrig = 4; Clock c; c.tempoValid = c.playing = c.ppqValid = true;
        auto e2 = fresh(); Out b = run(*e2, s, 3.0, tonegen, 128, &c);
        const double r = jump(b.l, 24000) / jump(a.l, 24000);
        std::printf("retrigger clicks (attack %.0f): sharpest corner x %.2f of the filter held open\n", att, r);
        CHECK(r < 4.0, "click on retrigger: %.1f", r);
    }
}

static void plumbing()
{
    auto gen = [](int i) { return pluck(std::fmod(i / (double)FS, 0.4), 130.8, 0.3, 0.6f); };
    Settings s; s.octave = 5; s.attack = 2; s.width = 60; s.dry = 3;
    // block sizes
    auto a0 = fresh(); Out ref = run(*a0, s, 1.5, gen, 128);
    for (int blk : { 1, 7, 32, 333, 512 })
    {
        auto e = fresh(); Out o = run(*e, s, 1.5, gen, blk);
        double d = 0; for (size_t i = 0; i < ref.l.size(); ++i) d = std::max(d, (double)std::fabs(o.l[i] - ref.l[i]) + std::fabs(o.r[i] - ref.r[i]));
        CHECK(d < 1e-6, "block %d differs by %g", blk, d);
    }
    // bypass
    Settings off = s; off.engage = false;
    auto e1 = fresh(); Out by = run(*e1, off, 1.0, gen);
    bool exact = true; for (int i = 0; i < (int)by.l.size(); ++i) exact = exact && by.l[(size_t)i] == gen(i) && by.r[(size_t)i] == gen(i);
    CHECK(exact, "bypass is not bit exact");
    // silence in, silence out; and after a note
    auto e2 = fresh(); Out z = run(*e2, s, 1.0, [](int) { return 0.0f; });
    double m = 0; for (float v : z.l) m = std::max(m, (double)std::fabs(v));
    CHECK(m == 0.0, "noise from silence %g", m);
    s.width = 0; s.reso = 10; s.guitar = 8;
    auto e3 = fresh(); Out t = run(*e3, s, 6.0, [](int i) { return i < 24000 ? pluck(i / (double)FS, 98, 0.3, 0.8f) : 0.0f; });
    std::printf("after a note: %.0f dBFS at 3 s, %.0f dBFS at 5.5 s\n", 20 * std::log10(rms(t.l, (int)(3 * FS), (int)(3.2 * FS)) + 1e-20), 20 * std::log10(rms(t.l, (int)(5.5 * FS), (int)(6 * FS)) + 1e-20));
    CHECK(rms(t.l, (int)(5.5 * FS), (int)(6 * FS)) < 1e-6, "tail never ends");
    // width is mono safe
    Settings w; w.width = 100; Settings n = w; n.width = 0;
    auto e4 = fresh(); auto e5 = fresh(); Out ow = run(*e4, w, 1.0, gen), on = run(*e5, n, 1.0, gen);
    double md = 0, side = 0; for (size_t i = 0; i < ow.l.size(); ++i) { md = std::max(md, std::fabs(0.5 * (ow.l[i] + ow.r[i]) - on.l[i])); side = std::max(side, (double)std::fabs(ow.l[i] - ow.r[i])); }
    std::printf("width 100: mono sum differs by %.2g, sides %.2f\n", md, side);
    CHECK(md < 1e-6 && side > 0.01, "width");
    // Bend off is bit identical
    Settings b = s; b.starve = 7; b.divide = 8; b.leak = 6; b.finger = 9; b.bleed = 7; b.cold = 8; b.diode = 2;
    auto e6 = fresh(); auto e7 = fresh(); Out c0 = run(*e6, s, 1.5, gen), c1 = run(*e7, b, 1.5, gen);
    CHECK(c0.l == c1.l && c0.r == c1.r, "Bend off changes the sound");
    b.bend = true;
    auto e8 = fresh(); Out c2 = run(*e8, b, 1.5, gen);
    CHECK(c2.l != c0.l, "Bend on does nothing");
    // each bend alone does something
    for (int k = 0; k < 7; ++k)
    {
        Settings q = s; q.bend = true;
        float* f[6] = { &q.starve, &q.divide, &q.leak, &q.finger, &q.bleed, &q.cold };
        if (k < 6) *f[k] = 8; else q.diode = 1;
        auto e9 = fresh(); Out c3 = run(*e9, q, 3.0, gen);
        auto ea = fresh(); Out c4 = run(*ea, s, 3.0, gen);
        double d = 0; for (size_t i = 0; i < c3.l.size(); ++i) d += std::fabs(c3.l[i] - c4.l[i]);
        CHECK(d / c3.l.size() > 1e-4, "bend %d silent", k);
    }
    // random settings: always finite and bounded
    Rng r;
    auto es = fresh();
    for (int k = 0; k < 150; ++k)
    {
        Settings q;
        float* f[] = { &q.trigger, &q.sub, &q.guitar, &q.octave, &q.square, &q.attack, &q.reso, &q.start, &q.stop, &q.rate, &q.dry, &q.starve, &q.divide, &q.leak, &q.finger, &q.bleed, &q.cold };
        for (float* p : f) *p = r.next() * 10;
        q.voicing = r.next() > .5; q.tracking = r.next() > .5; q.bend = r.next() > .5; q.diode = (int)(r.next() * 3); q.retrig = (int)(r.next() * 5); q.curve = r.next() > .5;
        q.width = r.next() * 100; q.gainDb = r.next() * 36 - 12; q.engage = r.next() > .1;
        Out o = run(*es, q, 0.08, [&r](int) { return (r.next() - 0.5f) * 1.8f; }, 1 + (int)(r.next() * 500));
        for (float v : o.l) if (!(std::fabs(v) < 8.0f)) { CHECK(false, "unbounded %g in round %d", v, k); return; }
    }
}

static void rates()
{
    double base = 0;
    for (float fs : { 48000.0f, 44100.0f, 96000.0f })
    {
        FS = fs;
        Settings s;
        auto e = fresh();
        Out o = run(*e, s, 2.0, [](int i) { return pluck(std::fmod(i / (double)FS, 0.5), 110, 0.4, 0.6f); });
        const double db = 20 * std::log10(rms(o.l, 0, (int)o.l.size()));
        if (base == 0) base = db;
        std::printf("%.0f Hz: %.2f dBFS\n", fs, db);
        CHECK(std::fabs(db - base) < 1.0, "sample rate %.0f changes the level", fs);
    }
    FS = 48000.0f;
}

static void cpu()
{
    Settings s; s.octave = 8; s.attack = 2; s.width = 100; s.dry = 5; s.bend = true; s.starve = s.divide = s.leak = s.finger = s.bleed = s.cold = 8; s.retrig = 4; s.diode = 1;
    auto e = fresh();
    std::vector<float> in(48000 * 20);
    for (size_t i = 0; i < in.size(); ++i) in[i] = pluck(std::fmod(i / (double)FS, 0.4), 130.8, 0.3, 0.6f);
    std::vector<float> a(128), b(128);
    e->set(s);
    Clock c;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 128 <= in.size(); i += 128) e->process(in.data() + i, in.data() + i, a.data(), b.data(), 128, c);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("CPU, everything on: %.2f %% of one PC core\n", sec / 20.0 * 100);
    CHECK(sec / 20.0 < 0.03, "CPU");
}

int main()
{
    tracking();
    sweeps();
    filter();
    attackTimes();
    trigger();
    aliasing();
    clicks();
    plumbing();
    rates();
    cpu();
    std::printf(fails ? "%d FAILED\n" : "all DSP tests passed\n", fails);
    return fails ? 1 : 0;
}
