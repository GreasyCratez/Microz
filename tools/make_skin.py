#!/usr/bin/env python3
"""Microz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview
    python tools/make_skin.py build/params.json x --scene build/s3 [--page bass|more]      (used by tools/stomp3d/bake.py)

Tabs (function keys):
  SYNTH  the pedal (ten sliders, footswitch, lamp; the colour bands follow GUITAR / BASS) and a second black box with four
         vertical Q-Link columns: SWEEP (Start, Stop, Rate, Resonance), VOICES (Sub, Guitar, Octave, Square),
         FEEL (Trigger, Attack, Gain, Voicing), OUT (Dry, Engage, Retrig, Level)
  MORE   Start, Stop, Rate, Resonance | Width, Curve, Voicing, Tracking, and a picture of the filter sweep
  BENT   the circuit-bent board (tools/bent_board.py + tools/bent_spec.py)
The 3D pictures are baked into tools/chassis*/ (checked in), so a normal build needs only Pillow and numpy.
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_overlay_data, menu_overlay_data,  # noqa: E402
                    overlay_component)
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face3d      # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
W, HT, SS = 1280, 628, 4
NAME = "Microz"

PARAMS = ["Level", "Trigger", "Sub Octave", "Guitar", "Octave", "Square Wave", "Attack Delay", "Resonance", "Start Freq",
          "Stop Freq", "Rate", "Engage", "Voicing", "Gain", "Tracking", "Retrig", "Dry", "Width", "Curve",
          "Starve", "Divide", "Leak", "Finger", "Bleed", "Cold", "Diodes", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Voicing": ["Guitar", "Bass"], "Tracking": ["Raw", "Clean"], "Retrig": ["Off", "1/4", "1/8", "1/8T", "1/16"],
           "Curve": ["RC", "Linear"], "Diodes": ["Si", "Ge", "LED"]}
BOOLS = ["Engage", "Bend"]
LIT = (188, 170, 255)                           # Guitar: the violet of its colour bands
LIT_BASS = (84, 172, 126)                       # Bass: the soft green of its bands
NEUTRAL = (208, 208, 200)                       # everything that is not a voicing: plain white light


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# widget tables (FLAT page positions; tools/face3d.py builds the 3D scene from them)
# ------------------------------------------------------------------------------------------------------------------
def knob(param, cx, cy, label, **kw):
    return dict(kind="knob", param=param, cx=cx, cy=cy, size=face3d.KNOB_D, style="cap", wy=cy + face3d.WIN_DN,
                ww=face3d.WIN_W, wh=face3d.WIN_H, label=label, **kw)


def key(param, text, cx, cy, w, h, idx=1, n=1, text_on=None, sizes=(20,), lit=NEUTRAL):
    img = "key_%s%s" % (param.lower().replace(" ", ""), "_%d" % idx if n > 1 else "")
    return dict(kind="button", param=param, id="%s %d" % (param, idx), idx=idx, n=n, cx=cx, cy=cy, w=w, h=h, radius=8, pad=6,
                text=text, text_on=text_on, sizes=list(sizes), lit=lit, glow=.55, ink=face3d.PRINT, ink_on=(14, 12, 22),
                on=img + "_on.png", off=img + "_off.png")


def face_widgets():
    F = face3d
    wg = [dict(kind="fader", param=n, id="f " + n, cx=x, y0=F.TRAVEL[0], y1=F.TRAVEL[1], w=F.CAP_D, h=F.CAP_D, color=F.CAP,
               line=(0, 0, 0), shape="dome", slot=F.SLOT, slot_rim=(62, 62, 68), cell_w=58, frames=64)
          for n, x in F.fader_x().items()]
    wg.append(dict(kind="led", param="Engage", id="Lamp", cx=F.LAMP[0], cy=F.LAMP[1], colors=[F.RED], off=(84, 26, 24), r=8.5,
                   strip="led_lamp.png", frames=2))
    wg.append(dict(kind="stomp", param="Engage", id="Engage", cx=F.STOMP[0], cy=F.STOMP[1], size=F.STOMP[2]))
    c, r = F.COLS, F.ROWS
    for col, items in enumerate((
            (("Start Freq", "START"), ("Stop Freq", "STOP"), ("Rate", "RATE"), ("Resonance", "RESO")),
            (("Sub Octave", "SUB"), ("Guitar", "GUITAR"), ("Octave", "OCTAVE"), ("Square Wave", "SQUARE")),
            (("Trigger", "TRIGGER"), ("Attack Delay", "ATTACK"), ("Gain", "GAIN")),
            (("Dry", "DRY"), None, ("Retrig", "RETRIG"), ("Level", "LEVEL")))):
        for row, it in enumerate(items):
            if it:
                wg.append(knob(it[0], c[col], r[row], it[1], **({"overlay": "menu overlay"} if it[0] == "Retrig" else {})))
    wg.append(key("Voicing", "GUITAR", c[2], r[3] - 27, 108, 46, idx=0, n=2, lit=LIT))
    wg.append(key("Voicing", "BASS", c[2], r[3] + 27, 108, 46, idx=1, n=2, lit=LIT_BASS))
    k = key("Engage", "OFF", c[3], r[1] + 4, 100, 54, text_on="ON", sizes=(22,))
    k["label"] = "ENGAGE"
    wg.append(k)
    return wg


def more_widgets():
    r = face3d.ROWS
    a, b = face3d.MORE_COLS
    wg = [knob(p, a, r[i], n) for i, (p, n) in enumerate((("Start Freq", "START"), ("Stop Freq", "STOP"), ("Rate", "RATE"), ("Resonance", "RESO")))]
    wg.append(knob("Width", b, r[0], "WIDTH"))
    wg.append(knob("Curve", b, r[1], "CURVE", overlay="menu overlay"))
    wg.append(key("Voicing", "GUITAR", b, r[2] - 27, 100, 46, idx=0, n=2, sizes=(19,), lit=LIT))
    wg.append(key("Voicing", "BASS", b, r[2] + 27, 100, 46, idx=1, n=2, sizes=(19,), lit=LIT_BASS))
    k = key("Tracking", "RAW", b, r[3] + 4, 100, 54, text_on="CLEAN", sizes=(22,))
    k["label"] = "TRACKING"
    wg.append(k)
    return wg


SYNTH_BANKS = [["Start Freq", "Stop Freq", "Rate", "Resonance"], ["Sub Octave", "Guitar", "Octave", "Square Wave"],
               ["Trigger", "Attack Delay", "Gain", "Voicing"], ["Dry", "Engage", "Retrig", "Level"]]
MORE_BANKS = [["Start Freq", "Stop Freq", "Rate", "Resonance"], ["Width", "Curve", "Voicing", "Tracking"]]
PAGES = [("SYNTH", "bg_synth.png", "", face_widgets, SYNTH_BANKS), ("MORE", "bg_more.png", "more", more_widgets, MORE_BANKS)]


# ------------------------------------------------------------------------------------------------------------------
# moving pictures
# ------------------------------------------------------------------------------------------------------------------
def band_strip(ch, bass_ch):
    """The lower band as a two-frame picture bound to Voicing: empty for Guitar, the green 'bass' print for Bass."""
    F = face3d
    x0, y0, w, h = ch.rect(F.FACE[0] + 3, F.FRAME_Y[1] + 6, F.FACE[2] - F.FACE[0] - 6, F.FACE[3] - F.FRAME_Y[1] - 8)
    a = np.asarray(ch.background().convert("RGB"), np.int16)[y0:y0 + h, x0:x0 + w]
    b = np.asarray(bass_ch.background().convert("RGB"), np.int16)[y0:y0 + h, x0:x0 + w]
    m = Image.fromarray(((np.abs(a - b).max(axis=2) > 6) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5))
    frame = Image.fromarray(b.astype(np.uint8)).convert("RGBA")
    frame.putalpha(m)
    strip = Image.new("RGBA", (w, h * 2), (0, 0, 0, 0))
    strip.paste(frame, (0, h))
    return strip, [x0, y0, w, h]


def marker_strip(ch, x, word, colour, frames=32):
    """A frequency marker that slides up its line: a lamp with its word."""
    F = face3d
    (tx, ty), (bx, by) = ch.at(x, F.AXIS_TOP), ch.at(x, F.AXIS_BOT)
    w = 176
    x0, y0 = int(round((tx + bx) / 2 - w / 2)), int(ty) - 24
    h = int(by - y0) + 24
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    font = ImageFont.truetype(face3d.SEMI, 18 * SS)
    for i in range(frames):
        t = i / (frames - 1)
        cy = by + (ty - by) * t - y0
        big = Image.new("RGBA", (w * SS, 48 * SS), colour + (0,))
        d = ImageDraw.Draw(big)
        for rad, al in ((16, 40), (12.5, 90), (9, 255)):
            d.ellipse([(w / 2 - rad) * SS, (24 - rad) * SS, (w / 2 + rad) * SS, (24 + rad) * SS], fill=colour + (al,))
        side = -1 if x == face3d.START_X else 1         # the words stand outside the two rails
        d.text(((w / 2 + side * 20) * SS, 24 * SS), word, font=font, fill=(244, 244, 240, 255), anchor="lm" if side > 0 else "rm")
        strip.alpha_composite(big.resize((w, 48), Image.LANCZOS), (0, i * h + int(round(cy)) - 24))
    return strip, [x0, y0, w, h]


def time_strip(ch, colour, frames=64):
    """The sweep time as a bar (log scale, 20 ms .. 3 s); RATE up = faster = shorter."""
    F = face3d
    (ax, ay), (bx, _) = ch.at(F.TIME_X[0], F.TIME_Y), ch.at(F.TIME_X[1], F.TIME_Y)
    w, h = int(bx - ax) + 24, 30
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for i in range(frames):
        rate = i / (frames - 1)
        sec = 3.0 * (0.02 / 3.0) ** rate
        frac = math.log(sec / 0.02) / math.log(150.0)
        big = Image.new("RGBA", (w * SS, h * SS), colour + (0,))
        d = ImageDraw.Draw(big)
        x1 = 12 + (w - 24) * frac
        d.rounded_rectangle([12 * SS, 10 * SS, max(x1, 20) * SS, 20 * SS], radius=5 * SS, fill=colour + (255,))
        d.ellipse([(x1 - 9) * SS, 6 * SS, (x1 + 9) * SS, 24 * SS], fill=(244, 244, 240, 255))
        strip.paste(big.resize((w, h), Image.LANCZOS), (0, i * h))
    return strip, [int(ax) - 12, int(ay) - 15, w, h]


# ------------------------------------------------------------------------------------------------------------------
def picture(param, img, box, frames):
    strip = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", img), ("numFrames", frames), ("handleName", "Data"))
    return entry(param + " picture " + img[:-4], "Image", strip, "%d %d %d %d" % tuple(box), "No", "Hide", "Always", remap=[("Data", H(param))])


def qrects(widgets, banks, ch):
    knobs = [w for w in widgets if w["kind"] in ("knob", "button")]
    out = []
    for b in banks:
        x, y, w, h = map(int, skin.qrect(knobs, b, pad=0, ch=ch).split())
        top = 88 if banks is MORE_BANKS else y              # MORE: take the knob names in
        out.append("%d %d %d %d" % (x, top, w, y + h - top))
    return out


def build_tui(cell_defs, pages, pictures):
    defs = list(cell_defs.items())
    bgc = "ff101012"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))
    tabs = []
    for fk, (name, bg, _, _, banks) in enumerate(PAGES):
        wg, ch = pages[name]
        kids = [picture(*p) for p in pictures[name]]
        kids += [skin.entry_for(w, H, [("Data", H(w["param"]))]) for w in wg]
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", fk), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], kids, bgc, bg_image=bg)),
                        ("qlinkBoundsData", qrects(wg, banks, ch))))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", len(PAGES)), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap_cols(cols):
        """Column banks: column c, read top to bottom, is Q-Links 13+c, 9+c, 5+c, 1+c."""
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", t + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap_cols(pg[4]))) for t, pg in enumerate(PAGES)]
    entries.append(obj(("Tab", len(PAGES) + 1), ("SubTab", 1), ("Bank Direction", "Column"),
                       ("Q-Links", qmap_cols(bent_spec.qlink_columns(bent_spec.SPEC)))))
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", qmap_cols(SYNTH_BANKS)))


# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Level": 0.0, "Trigger": 6.0, "Sub Octave": 7.0, "Guitar": 3.0, "Octave": 2.0, "Square Wave": 5.5, "Attack Delay": 1.0,
        "Resonance": 6.0, "Start Freq": 8.0, "Stop Freq": 3.0, "Rate": 5.0, "Engage": 1, "Voicing": 0, "Gain": 0.0,
        "Tracking": 1, "Retrig": 0, "Dry": 0.0, "Width": 30.0, "Curve": 0}
DEMO_TEXT = {"Level": "+0.0 dB", "Trigger": "6.0", "Sub Octave": "7.0", "Guitar": "3.0", "Octave": "2.0", "Square Wave": "5.5",
             "Attack Delay": "11 ms", "Resonance": "6.0", "Start Freq": "2.59 kHz", "Stop Freq": "317 Hz", "Rate": "245 ms",
             "Gain": "+0.0 dB", "Retrig": "Off", "Dry": "0.0", "Width": "30 %", "Curve": "RC"}
RANGE = {"Level": (-24, 12), "Gain": (-12, 24), "Width": (0, 100)}


def make_norm(demo):
    def norm_of(p):
        v = demo.get(p, 0)
        if p in CHOICES:
            return v / max(1, len(CHOICES[p]) - 1)
        if p in BOOLS:
            return float(v)
        lo, hi = RANGE.get(p, (0, 10))
        return (v - lo) / (hi - lo)
    return norm_of


def render_preview(bg, widgets, assets, pics, rects=(), demo=DEMO, texts=DEMO_TEXT):
    im = bg.convert("RGBA")
    norm_of = make_norm(demo)
    for param, img, box, frames in pics:
        im.alpha_composite(stomp3d.frame(assets[img], int(round(norm_of(param) * (frames - 1))), frames), (box[0], box[1]))
    font = ImageFont.truetype(face3d.SEMI, 22)
    for w in widgets:
        skin.preview(im, w, assets, norm_of, texts.get(w["param"], ""), font, face3d.VALUE)
    d = ImageDraw.Draw(im, "RGBA")
    for qr in rects:
        x, y, w, h = map(int, qr.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im.convert("RGB")


def layout_check(name, widgets, rects):
    errs = []
    for wd in widgets:
        x, y, w, h = wd.get("cell") or wd.get("box")
        if x < 0 or y < 0 or x + w > W or y + h > HT:
            errs.append("%s: %s off the page (%d %d %d %d)" % (name, wd["param"], x, y, w, h))
        for qr in rects:
            qx, qy, qw, qh = map(int, qr.split())
            inside = x >= qx and y >= qy and x + w <= qx + qw and y + h <= qy + qh
            overlap = x < qx + qw and x + w > qx and y < qy + qh and y + h > qy
            if overlap and not inside:
                errs.append("%s: Q-Link frame %s cuts %s (%d %d %d %d)" % (name, qr, wd["param"], x, y, w, h))
    return errs


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are not the skin's: %s" % names)
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page", default="", help="with --scene: bass = the Bass colour bands, more = page 2")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        face3d.build(more_widgets() if a.page == "more" else face_widgets(), a.page).export(a.scene)
        return
    chs = {"SYNTH": stomp3d.Chassis(CHASSIS), "MORE": stomp3d.Chassis(CHASSIS + "_more")}
    bass = stomp3d.Chassis(CHASSIS + "_bass")
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    pages = {}
    pointers = {"cap": dict(color=(24, 22, 28), width=5.0, edge=None, r0=.12)}
    for name, _, _, wfn, _ in PAGES:
        wg = skin.place(chs[name], wfn(), val_h=25)
        pages[name] = (wg, chs[name])
        skin.save_parts(chs[name], wg, save, pointers, face3d.SEMI)
    pictures = {"SYNTH": [], "MORE": []}
    st, box = band_strip(chs["SYNTH"], bass)
    save("band.png", st)
    pictures["SYNTH"].append(("Voicing", "band.png", box, 2))
    ch = chs["MORE"]
    for param, img, (st, box) in (("Start Freq", "mk_start.png", marker_strip(ch, face3d.START_X, "START", (176, 154, 255))),
                                  ("Stop Freq", "mk_stop.png", marker_strip(ch, face3d.STOP_X, "STOP", (84, 214, 150))),
                                  ("Rate", "mk_time.png", time_strip(ch, (176, 154, 255)))):
        save(img, st)
        pictures["MORE"].append((param, img, box, len(range(st.height)) // box[3]))
    backgrounds = {}
    for name, bgname, _, _, _ in PAGES:
        backgrounds[name] = chs[name].background()
        backgrounds[name].convert("RGB").save(os.path.join(a.out, bgname), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cell_defs = {}
    for name in pages:
        cell_defs.update(skin.defs(pages[name][0], face3d.VALUE, height=23.0))
    errs = []
    for name, _, _, _, banks in PAGES:
        wg, ch = pages[name]
        errs += layout_check(name, wg, qrects(wg, banks, ch))
    if errs:
        sys.exit("make_skin: layout problems:\n  " + "\n  ".join(errs))
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_tui(cell_defs, pages, pictures)) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for name, _, _, _, banks in PAGES:
            wg, ch = pages[name]
            rects = qrects(wg, banks, ch)
            render_preview(backgrounds[name], wg, assets, pictures[name]).save(os.path.join(a.preview, "%s - %s.png" % (NAME, name)))
            render_preview(backgrounds[name], wg, assets, pictures[name], rects).save(os.path.join(a.preview, "%s - %s q-links.png" % (NAME, name)))
        wg = pages["SYNTH"][0]
        demo = dict(DEMO, Voicing=1, Engage=1)
        demo.update({"Trigger": 8.0, "Sub Octave": 9.0, "Guitar": 5.0, "Octave": 0.0, "Square Wave": 2.0, "Attack Delay": 0.0,
                     "Resonance": 4.0, "Start Freq": 7.0, "Stop Freq": 4.0, "Rate": 6.0})
        texts = dict(DEMO_TEXT, **{"Trigger": "8.0", "Sub Octave": "9.0", "Guitar": "5.0", "Octave": "0.0", "Square Wave": "2.0",
                                   "Attack Delay": "Off", "Resonance": "4.0", "Start Freq": "851 Hz", "Stop Freq": "241 Hz", "Rate": "148 ms"})
        render_preview(backgrounds["SYNTH"], wg, assets, pictures["SYNTH"], demo=demo, texts=texts).save(os.path.join(a.preview, "%s - SYNTH bass.png" % NAME))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "%s - BENT.png" % NAME))
        shots = os.path.join(os.path.dirname(os.path.abspath(a.preview)), "screenshots")
        os.makedirs(shots, exist_ok=True)
        page = Image.open(os.path.join(a.preview, "%s - SYNTH.png" % NAME)).convert("RGB")
        shot = Image.new("RGB", (W, 640))
        shot.paste(page, (0, 6))
        shot.paste(page.crop((0, 0, W, 1)).resize((W, 6)), (0, 0))
        shot.paste(page.crop((0, HT - 1, W, HT)).resize((W, 6)), (0, HT + 6))
        shot.save(os.path.join(shots, "microz.png"), optimize=True)
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
