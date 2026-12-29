// demos.cpp - renders five demo WAVs (build/demos/) from five programs through the engine, and prints their numbers.
// Build and run with python tools/demos.py. SPDX-License-Identifier: MIT
#include "microz_engine.h"
#include "microz_params.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace mcr;

struct Prog { std::string name; std::vector<float> v; };
struct Microz { std::vector<Prog> list; void addProgram(const char* n, std::vector<float> v) { list.push_back({ n, std::move(v) }); } void addPrograms(); };
#include "microz_programs.h"

static const double PI = 3.14159265358979323846;
static const int FS = 48000;

static Settings settings(const std::vector<float>& v)
{
    Settings s;
    s.levelDb = v[kLevel];
    s.trigger = v[kTrigger]; s.sub = v[kSub]; s.guitar = v[kGuitar]; s.octave = v[kOctave]; s.square = v[kSquare];
    s.attack = v[kAttack]; s.reso = v[kReso]; s.start = v[kStart]; s.stop = v[kStop]; s.rate = v[kRate];
    s.engage = v[kEngage] > 0.5f;
    s.voicing = (int)v[kVoicing]; s.gainDb = v[kGain]; s.tracking = (int)v[kTracking]; s.retrig = (int)v[kRetrig];
    s.dry = v[kDry]; s.width = v[kWidth]; s.curve = (int)v[kCurve];
    s.bend = v[kBend] > 0.5f;
    s.starve = v[kBStarve]; s.divide = v[kBDivide]; s.leak = v[kBLeak]; s.finger = v[kBFinger];
    s.bleed = v[kBBleed]; s.cold = v[kBCold]; s.diode = (int)v[kBDiode];
    return s;
}

static void note(std::vector<float>& x, double at, double len, double hz, double amp)
{
    static const double h[6] = { 1, .7, .45, .28, .16, .1 };
    const int a = (int)(at * FS), n = (int)(len * FS);
    for (int i = 0; i < n && a + i < (int)x.size(); ++i)
    {
        const double t = i / (double)FS;
        double v = 0;
        for (int k = 0; k < 6; ++k) v += h[k] * std::sin(2 * PI * hz * (k + 1) * t) * std::exp(-t * (1 + k * .9) / .9);
        const double env = std::min(1.0, t / .002) * std::min(1.0, (len - t) / .02);
        x[(size_t)(a + i)] += (float)(amp * .4 * v * env);
    }
}

static void drums(std::vector<float>& x)
{
    uint32_t r = 1;
    for (int step = 0; step < 32; ++step)
    {
        const int a = step * FS / 4;                       // eighths at 120 BPM
        for (int i = 0; i < FS / 6 && a + i < (int)x.size(); ++i)
        {
            const double t = i / (double)FS;
            r = r * 1664525u + 1013904223u;
            const double nz = (int)(r >> 16) / 32768.0 - 1.0;
            double v = nz * .12 * std::exp(-t / .02);
            if (step % 4 == 0) v += .5 * std::sin(2 * PI * (48 * t + 40 * .03 * (1 - std::exp(-t / .03)))) * std::exp(-t / .12);
            if (step % 4 == 2) v += .3 * nz * std::exp(-t / .07);
            x[(size_t)(a + i)] += (float)v;
        }
    }
}

static void wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::printf("cannot write %s\n", path.c_str()); return; }
    const uint32_t n = (uint32_t)l.size(), data = n * 4, riff = 36 + data, rate = FS, bps = FS * 4, fmt = 16;
    const uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fmt, 4, 1, f);
    std::fwrite(&pcm, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&bps, 4, 1, f);
    std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i)
        for (float v : { l[i], r[i] })
        {
            const int16_t s = (int16_t)std::lrint(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f);
            std::fwrite(&s, 2, 1, f);
        }
    std::fclose(f);
}

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : ".";
    Microz m; m.addPrograms();
    struct D { const char* file; const char* program; int src; };
    const D demos[] = { { "1-init-guitar-riff", "Init", 0 }, { "2-sub-bass-line", "Sub Bass Line", 1 }, { "3-loop-eighths-chord", "Loop Eighths", 2 },
                        { "4-drum-synth", "Drum Synth", 3 }, { "5-bowed-strings", "Bowed Strings", 4 } };
    int bad = 0;
    for (const D& d : demos)
    {
        const Prog* p = nullptr;
        for (const Prog& q : m.list) if (q.name == d.program) p = &q;
        if (!p) { std::printf("no program %s\n", d.program); return 1; }
        std::vector<float> in((size_t)(8 * FS), 0.0f);
        const double riff[8] = { 110, 130.81, 146.83, 164.81, 196, 164.81, 146.83, 130.81 };
        if (d.src == 0) for (int i = 0; i < 14; ++i) note(in, i * .5, .45, riff[i % 8] * (i >= 8 ? 2 : 1), .5);
        if (d.src == 1) for (int i = 0; i < 14; ++i) note(in, i * .5, .48, riff[(i * 3) % 8] / 2, .55);
        if (d.src == 2) for (int i = 0; i < 4; ++i) { note(in, i * 1.75, 1.7, 220, .25); note(in, i * 1.75, 1.7, 277.18, .2); note(in, i * 1.75, 1.7, 329.63, .2); }
        if (d.src == 3) drums(in);
        if (d.src == 4) for (int i = 0; i < 4; ++i) note(in, i * 1.75, 1.7, riff[i * 2] * 2, .5);
        Engine e; e.prepare(FS); e.set(settings(p->v));
        std::vector<float> l(in.size()), r(in.size());
        Clock c; c.tempoValid = true; c.playing = true; c.ppqValid = true; c.bpm = 120;
        for (size_t at = 0; at < in.size(); at += 128)
        {
            const int n = (int)std::min<size_t>(128, in.size() - at);
            c.ppq = at / (double)FS * 2.0;
            e.process(in.data() + at, in.data() + at, l.data() + at, r.data() + at, n, c);
        }
        double peak = 0, sum = 0, inSum = 0, dc = 0; int nans = 0;
        for (size_t i = 0; i < l.size(); ++i)
        {
            if (!std::isfinite(l[i])) ++nans;
            peak = std::max(peak, (double)std::max(std::fabs(l[i]), std::fabs(r[i])));
            sum += (double)l[i] * l[i]; inSum += (double)in[i] * in[i]; dc += l[i];
        }
        const double db = 10 * std::log10(sum / inSum + 1e-20);
        std::printf("%-22s %-14s peak %.2f  rms vs input %+.1f dB  dc %+.4f  not-finite %d\n", d.file, d.program, peak, db, dc / l.size(), nans);
        if (nans || peak >= 0.99 || std::fabs(dc / l.size()) > 0.01) ++bad;
        wav(out + "/" + d.file + ".wav", l, r);
    }
    std::printf(bad ? "%d demo(s) FAILED\n" : "all demos in range\n", bad);
    return bad ? 1 : 0;
}
