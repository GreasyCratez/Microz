#!/usr/bin/env python3
"""Writes src/microz_programs.h from the table below. Level values are matched to bypass by measurement:
python tools/programs.py --match  (runs briefs/level_check.exe on the built library and rewrites tools/levels.json)."""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.path.join(PROJ, "..", ".."))
ORDER = "level trig sub gtr octv sq atk res start stop rate engage voice gain trk retrig dry width curve starve divide leak finger bleed cold diode bend".split()
BASE = dict(level=0, trig=6, sub=7, gtr=3, octv=0, sq=5.5, atk=0, res=6, start=8, stop=3, rate=5, engage=1, voice=0, gain=0, trk=1, retrig=0, dry=0,
            width=0, curve=0, starve=0, divide=0, leak=0, finger=0, bleed=0, cold=0, diode=0, bend=0)


def p(name, **k):
    return name, dict(BASE, **k)


PROGRAMS = [
    p("Init"),
    p("Fat Sweep", sub=8, gtr=2, sq=7, res=7, start=9, stop=2, rate=4),
    p("Sub Bass Line", voice=1, sub=9, gtr=4, sq=3, res=4, start=7, stop=4, rate=6),
    p("Square Lead", sub=3, gtr=0, sq=9, res=6, start=8, stop=6, rate=6),
    p("Octave Fuzz", sub=0, gtr=2, octv=8, sq=7, res=3, start=9, stop=8, rate=6),
    p("Bowed Strings", sub=4, gtr=6, octv=5, sq=2, atk=3.5, res=2, start=4, stop=7, rate=2, trig=5),
    p("Blown Reed", sub=0, gtr=3, octv=4, sq=7, atk=2.5, res=7, start=3, stop=6, rate=4),
    p("Quack Funk", sub=2, gtr=7, sq=4, res=8, start=3, stop=8, rate=7, trig=7),
    p("Laser Drop", sub=6, sq=8, res=9, start=10, stop=1, rate=6),
    p("Rise Up", sub=6, sq=6, res=7, start=1, stop=9, rate=3),
    p("Dub Organ", sub=8, gtr=0, octv=7, sq=0, atk=1, res=2, start=6, stop=6),
    p("Drum Synth", sub=7, gtr=5, sq=6, res=8, start=9, stop=2, rate=7, trig=6, dry=5),
    p("Kick Trigger", voice=1, sub=10, gtr=3, sq=2, res=7, start=6, stop=1, rate=7, trig=5, dry=4),
    p("Hats Talk", sub=0, gtr=8, octv=3, sq=6, res=9, start=5, stop=9, rate=8, trig=8, dry=3),
    p("Loop Quarters", retrig=1, sub=6, gtr=6, sq=5, res=8, start=9, stop=3, rate=5, dry=2),
    p("Loop Eighths", retrig=2, sub=5, gtr=7, sq=4, res=8, start=8, stop=3, rate=7, dry=2),
    p("Triplet Bounce", retrig=3, sub=7, gtr=4, sq=6, res=7, start=3, stop=8, rate=7),
    p("Sixteenth Acid", retrig=4, sub=4, gtr=3, sq=8, res=9, start=8, stop=2, rate=8),
    p("Pad Swell", retrig=1, atk=4, sub=4, gtr=7, octv=5, sq=1, res=3, start=2, stop=7, rate=1, width=60, dry=3),
    p("Keys Phatten", sub=6, gtr=8, sq=2, res=3, start=8, stop=7, rate=5, dry=4, width=30),
    p("Vinyl Mix Sweep", gtr=9, sub=2, sq=1, res=5, start=10, stop=5, rate=3, dry=3),
    p("Half Time Womp", retrig=1, voice=1, sub=8, gtr=3, sq=7, res=9, start=2, stop=8, rate=4, curve=1),
    p("Slap Synth", voice=1, sub=4, gtr=6, octv=3, sq=6, res=6, start=9, stop=5, rate=6, trig=7, dry=5),
    p("Bass Bow", voice=1, sub=7, gtr=5, octv=2, sq=3, atk=3, res=3, start=3, stop=7, rate=3),
    p("Deep Floor", voice=1, sub=10, gtr=2, sq=2, res=4, start=3, stop=2, rate=5),
    p("Buzz Bass", voice=1, sub=6, gtr=0, sq=10, res=6, start=8, stop=4, rate=6),
    p("Fixed Vowel", sub=4, gtr=3, sq=7, res=9, start=5, stop=5, width=20),
    p("Raw Glitch", trk=0, sub=8, octv=6, sq=6, gtr=1, res=5, start=8, stop=4, rate=5),
    p("Wide Synth", sub=6, gtr=2, octv=5, sq=6, res=6, start=8, stop=4, rate=4, width=80),
    p("Bent: Miscount", bend=1, divide=6, sub=9, sq=4, gtr=2),
    p("Bent: Leaky Cap", bend=1, leak=8, finger=3, res=8, start=9, stop=3, rate=4),
    p("Bent: Sag Germ", bend=1, starve=4, diode=1, sq=9, sub=5, gtr=1),
    p("Bent: Cold Wire", bend=1, cold=6, bleed=5, diode=2, octv=5, sq=7, res=7),
]
LEVELS = os.path.join(HERE, "levels.json")


def write():
    lv = json.load(open(LEVELS)) if os.path.isfile(LEVELS) else {}
    rows = []
    for name, d in PROGRAMS:
        d = dict(d, level=lv.get(name, d["level"]))
        rows.append('        { "%s", { %s } },' % (name, ", ".join(("%gf" % d[k]) if "." in "%g" % d[k] else "%g" % d[k] for k in ORDER)))
    with open(os.path.join(PROJ, "src", "microz_programs.h"), "w", newline="\n") as f:
        f.write("""// microz_programs.h - the programs (one value per parameter, in parameter order). WRITTEN BY tools/programs.py: the
// Level values are matched to bypass by measurement (briefs/level_check.exe). SPDX-License-Identifier: MIT
#pragma once

inline void Microz::addPrograms()
{
    static const struct { const char* name; float v[kNumParams]; } list[] = {
%s
    };
    for (const auto& pr : list) addProgram(pr.name, std::vector<float>(pr.v, pr.v + kNumParams));
}
""" % "\n".join(rows))


def match():
    """Level per program: mean of level_check's two signals at -0.3 dB, but never more than wet_check's +0.8 dB over the
    input and peaks kept down."""
    import math
    dll = os.path.join(PROJ, "build", "native", "microz.dll")
    run = lambda exe: subprocess.run([os.path.join(SDK, "briefs", exe), dll], capture_output=True, text=True).stdout  # noqa: E731
    out, wet = run("level_check.exe"), run("wet_check.exe")
    lv = json.load(open(LEVELS)) if os.path.isfile(LEVELS) else {}
    for name, _ in PROGRAMS:
        m = re.search(r"^%s\s+pluck\s+([+-][\d.]+) dB\s+pad\s+([+-][\d.]+) dB\s+peak\s+([\d.]+)" % re.escape(name), out, re.M)
        w = re.search(r"^%s\s+([+-][\d.]+) \(.*?\s([\d.]+)\s+(?:PASS|WARN|FAIL)" % re.escape(name), wet, re.M)
        if not m or not w:
            sys.exit("no level for " + name)
        pl, pad, peak = map(float, m.groups())
        worst, wpeak = map(float, w.groups())
        delta = min(-0.3 - (pl + pad) / 2, 0.8 - worst, 20 * math.log10(0.86 / peak), 20 * math.log10(0.97 / wpeak))
        lv[name] = round(max(-24.0, min(12.0, lv.get(name, 0) + delta)), 1)
    json.dump(lv, open(LEVELS, "w"), indent=1)


if __name__ == "__main__":
    if "--match" in sys.argv:
        match()
    write()
