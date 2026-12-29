"""Microz in 3D: the pedal (white die-cast edge, black silk face, ten sliders, colour blocks, one chrome stomp) and beside it
a second black box with a white edge, both on the butcher-block desk. make_skin.py --scene DIR [--page bass|more] writes a
page; tools/stomp3d/bake.py [--page=bass|more] bakes it into tools/chassis[_bass|_more]/.
All positions are FLAT page pixels; the bake maps them to where they land on the screen.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

K = stomp3d.K
SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")

EDGE = (228, 228, 222)                        # the bare die-cast edge, softened so it does not glare
BLACK = (17, 17, 19)
PRINT = (244, 244, 240)
DIM = (176, 178, 184)
BLOCK = {0: (146, 122, 214), 1: (56, 170, 112)}     # Guitar: violet, Bass: green (both a little towards grey)
CAP = (236, 235, 228)
RED = (255, 60, 48)
GLASS, RIM = (8, 8, 11), (150, 150, 156)
VALUE = (232, 228, 255)

PEDAL = [24, 12, 668, 604]
DECK = [712, 12, 546, 604]
FACE = (PEDAL[0] + 14, PEDAL[1] + 14, PEDAL[0] + PEDAL[2] - 14, PEDAL[1] + PEDAL[3] - 14)   # the black silk screen
MORE_BOX = [290, 12, 700, 604]
MORE_COLS = (368, 508)

# ---- the ten sliders -------------------------------------------------------------------------------------------------
CELL, GAP, X0 = 59, 5, 42
GROUPS = [(None, ["Trigger"]), ("VOICE MIX", ["Sub Octave", "Guitar", "Octave", "Square Wave"]), (None, ["Attack Delay"]),
          ("FILTER SWEEP", ["Resonance", "Start Freq", "Stop Freq", "Rate"])]
PRINTED = {"Trigger": "TRIGGER", "Sub Octave": "SUB OCTAVE", "Guitar": "GUITAR", "Octave": "OCTAVE", "Square Wave": "SQUARE WAVE",
           "Attack Delay": "ATTACK DELAY", "Resonance": "RESONANCE", "Start Freq": "START FREQ", "Stop Freq": "STOP FREQ", "Rate": "RATE"}
FRAME_Y = (52, 308)
TITLE_Y = 67
SLOT = (86, 296)
TRAVEL = (101, 281)                            # cap centre at 10 and at 0
CAP_D = 31
SLOT_DX, NAME_DX = 39, 14


def layout():
    """[(group title, x0, x1, [(param, cell left)])]"""
    out, x = [], X0
    for title, names in GROUPS:
        cells = []
        for n in names:
            cells.append((n, x))
            x += CELL
        out.append((title, cells[0][1], x, cells))
        x += GAP
    return out


def fader_x():
    return {n: x + SLOT_DX for _, _, _, cells in layout() for n, x in cells}


# ---- the lower half ---------------------------------------------------------------------------------------------------
STOMP = (356, 522, 88)
LAMP = (459, 385)
TOP_BLOCK = (60, 326, 424, 390)
LOW_BLOCK = (60, 481, 660, 590)
NAME_TOP, NAME_H = 401, 66
MARK_AT = (574, 357, 134)


def letters():
    """MICROZ as our own very wide letters: [(letter, x, width, solid)]."""
    seq = [("M", 98), ("I", 34), ("C", 88), ("R", 90), ("O", 96), ("Z", 90)]
    gap = 13
    total = sum(w for _, w in seq) + gap * (len(seq) - 1)
    x = (FACE[0] + FACE[2]) / 2 - total / 2
    out = []
    for i, (c, w) in enumerate(seq):
        out.append((c, x, w, i >= 3))
        x += w + gap
    return out


def letter_mask(c, w, h=NAME_H, t=19.0, tv=15.0):
    """One letter as an L mask, w x h flat px at 4x. t = upright stroke, tv = level stroke."""
    im = Image.new("L", (int(w * K), int(h * K)), 0)
    d = ImageDraw.Draw(im)

    def poly(pts, v=255):
        d.polygon([(a * K, b * K) for a, b in pts], fill=v)

    def rr(x0, y0, x1, y1, r, v=255):
        d.rounded_rectangle([x0 * K, y0 * K, x1 * K - 1, y1 * K - 1], radius=max(0, r) * K, fill=v)

    if c == "I":
        rr(0, 0, w, h, 2)
    elif c == "M":
        poly([(0, h), (0, 0), (t * 1.25, 0), (w / 2, h * .50), (w - t * 1.25, 0), (w, 0), (w, h), (w - t, h), (w - t, h * .34),
              (w / 2 + t * .42, h * .80), (w / 2 - t * .42, h * .80), (t, h * .34), (t, h)])
    elif c in "CO":
        rr(0, 0, w, h, h * .34)
        rr(t, tv, w - t, h - tv, h * .34 - tv, 0)
        if c == "C":
            poly([(w * .55, h * .34), (w + 1, h * .34), (w + 1, h * .66), (w * .55, h * .66)], 0)
    elif c == "R":
        rr(0, 0, w * .96, h * .64, h * .26)
        rr(0, 0, t, h * .64, 0)
        poly([(0, 0), (t, 0), (t, h), (0, h)])
        rr(t, tv, w * .96 - t, h * .64 - tv, h * .14, 0)
        poly([(w * .42, h * .56), (w * .70, h * .56), (w, h), (w - t * 1.25, h)])
    elif c == "Z":
        poly([(0, 0), (w, 0), (w, tv), (t * 1.45, h - tv), (w, h - tv), (w, h), (0, h), (0, h - tv), (w - t * 1.45, tv), (0, tv)])
    return im


def page_mask():
    return Image.new("L", (stomp3d.W * K, stomp3d.HT * K), 0)


def name_art(pr, voice):
    """The name across the colour blocks: MIC outlined, ROZ solid, with a black moat so it reads over anything."""
    solid_all, ink = page_mask(), page_mask()
    for c, x, w, solid in letters():
        m = letter_mask(c, w)
        at = (int(x * K), int(NAME_TOP * K))
        solid_all.paste(255, at, m)
        if solid:
            ink.paste(255, at, m)
        else:
            r = int(3.4 * K)
            pad = Image.new("L", (m.width + 4 * r, m.height + 4 * r), 0)     # room round it, or the filter keeps the borders
            pad.paste(m, (2 * r, 2 * r))
            inner = pad.filter(ImageFilter.MinFilter(r * 2 + 1)).crop((2 * r, 2 * r, 2 * r + m.width, 2 * r + m.height))
            line = m.copy()
            line.paste(0, (0, 0), inner)
            ink.paste(255, at, line)
    moat = solid_all.filter(ImageFilter.GaussianBlur(4 * K)).point(lambda v: 255 if v > 14 else 0)
    black = Image.new("RGBA", solid_all.size, BLACK + (255,))
    black.putalpha(moat)
    pr.im.alpha_composite(black)
    white = Image.new("RGBA", solid_all.size, PRINT + (255,))
    white.putalpha(ink)
    pr.im.alpha_composite(white)
    ls = letters()
    pr.note("MICROZ", (ls[0][1], NAME_TOP, ls[-1][1] + ls[-1][2], NAME_TOP + NAME_H))


def blocks(pr, voice):
    """The two bands of colour blocks, cut by black lines like a keyboard."""
    col = BLOCK[voice]
    d = pr.d
    x0, y0, x1, y1 = TOP_BLOCK
    d.rectangle([x0, y0, x1, y1], fill=col)
    for k in range(1, 7):
        x = x0 + (x1 - x0) * k / 7
        d.line([(x, y0 - 1), (x, y1 + 1)], fill=BLACK, width=5, caps=False)
    for k in range(1, 6):
        y = y0 + (y1 - y0) * k / 6
        d.line([(x0 - 1, y), (x1 + 1, y)], fill=BLACK, width=2.6, caps=False)
    x0, y0, x1, y1 = LOW_BLOCK
    d.rectangle([x0, y0, x1, y1], fill=col)
    for k in range(1, 11):
        x = x0 + (x1 - x0) * k / 11
        d.line([(x, y0 - 1), (x, y1 + 1)], fill=BLACK, width=5, caps=False)
    for k in range(1, 8):
        y = y0 + (y1 - y0) * k / 8
        d.line([(x0 - 1, y), (x1 + 1, y)], fill=BLACK, width=3.0 if k != 3 else 7.0, caps=False)


def silk(pr, rect, radius):
    x0, y0, x1, y1 = rect
    pr.d.rounded_rectangle([x0, y0, x1, y1], radius=radius, fill=BLACK)


def power_symbol(pr, x, y):
    """9V with the centre-negative sign, as on any pedal."""
    pr.text((x - 24, y), "9V", SEMI, 19, PRINT, track=.5)
    d = pr.d
    d.ellipse([x - 4, y - 9, x + 14, y + 9], outline=PRINT, width=2.0)
    d.ellipse([x + 2, y - 3, x + 8, y + 3], fill=PRINT)
    d.line([(x + 5, y), (x + 24, y)], fill=PRINT, width=2.0)
    d.rectangle([x + 9, y - 6, x + 17, y - 3], fill=BLACK)
    pr.text((x + 30, y - 1), "+", SEMI, 19, PRINT, track=0)
    pr.note("power sign", (x - 4, y - 9, x + 24, y + 9))


def pedal_print(pr, sc, voice):
    silk(pr, FACE, 22)
    power_symbol(pr, 358, 39)
    d = pr.d
    for title, gx0, gx1, cells in layout():
        d.rounded_rectangle([gx0 + 1, FRAME_Y[0], gx1 - 1, FRAME_Y[1]], radius=3, outline=PRINT, width=2.0)
        with pr.layer(opacity=.60) as ld:                                  # the thin scale lines
            for k in range(11):
                y = TRAVEL[0] + (TRAVEL[1] - TRAVEL[0]) * k / 10
                ld.line([(gx0 + 4, y), (gx1 - 4, y)], fill=PRINT + (255,), width=1.5 if k % 5 == 0 else .8, caps=False)
        if title:
            w = stomp3d.text_width(SEMI, 21, title, 1.0)
            cx = (gx0 + gx1) / 2
            d.rectangle([cx - w / 2 - 9, TITLE_Y - 9, cx + w / 2 + 9, TITLE_Y + 9], fill=BLACK)
            pr.text((cx, TITLE_Y), title, SEMI, 21, PRINT, track=1.0)
        for name, x in cells:
            word = PRINTED[name]
            h = stomp3d.text_width(SEMI, 19, word, .9)
            cy = 196
            d.rectangle([x + NAME_DX - 9, cy - h / 2 - 5, x + NAME_DX + 9, cy + h / 2 + 5], fill=BLACK)
            pr.text((x + NAME_DX, cy), word, SEMI, 19, PRINT, track=.9, angle=90)
    for y, t in zip((TRAVEL[0], sum(TRAVEL) / 2, TRAVEL[1]), ("10", "5", "0")):
        pr.text((662, y), t, SEMI, 18, PRINT, track=.3)
    blocks(pr, voice)
    if voice == 1:
        for dx, dy in ((-3, 0), (3, 0), (0, -3), (0, 3), (-2, -2), (2, 2), (2, -2), (-2, 2)):
            pr.text((142 + dx, 369 + dy), "bass", SEMI, 56, BLACK, track=2.0, check=False)
        pr.text((142, 369), "bass", SEMI, 56, PRINT, track=2.0)
    name_art(pr, voice)
    pr.mark(gc_mark, MARK_AT[0], MARK_AT[1], MARK_AT[2], PRINT)
    pr.text((51, 441), "OUTPUT", SEMI, 18.5, PRINT, track=1.2, angle=90)
    pr.text((668, 441), "INPUT", SEMI, 18.5, PRINT, track=1.2, angle=90)


# ---- the second box ---------------------------------------------------------------------------------------------------
COLS = [797, 922, 1047, 1172]                 # four Q-Link columns
ROWS = [122, 256, 390, 524]
KNOB_D, NAME_UP, WIN_DN, WIN_W, WIN_H = 62, 45, 50, 108, 28
HEADS = ["SWEEP", "VOICES", "FEEL", "OUT"]


def column_frame(pr, cx, title, y0=34, y1=596, w=118):
    d = pr.d
    d.rounded_rectangle([cx - w / 2, y0 + 16, cx + w / 2, y1], radius=4, outline=(214, 214, 210), width=1.8)
    tw = stomp3d.text_width(SEMI, 20, title, 1.4)
    d.rectangle([cx - tw / 2 - 8, y0 + 8, cx + tw / 2 + 8, y0 + 24], fill=BLACK)
    pr.text((cx, y0 + 16), title, SEMI, 20, PRINT, track=1.4)


def knob_labels(pr, items):
    for x, y, name in items:
        pr.text((x, y - NAME_UP), name, SEMI, 19, PRINT, track=1.0)


def deck_print(pr, sc):
    silk(pr, (DECK[0] + 11, DECK[1] + 11, DECK[0] + DECK[2] - 11, DECK[1] + DECK[3] - 11), 16)
    for x, t in zip(COLS, HEADS):
        column_frame(pr, x, t)


def build(widgets, page=""):
    styles = {"cap": dict(shape="dome", height=.30, skirt=CAP, cap_color=CAP, metal=0.0, rough=.30, coat=.5, cap=.76, flutes=40)}
    if page == "more":
        slabs = [dict(id="more", rect=list(MORE_BOX), height=.55, radius=30, color=EDGE, finish="satin", bevel=.07)]
    else:
        slabs = [dict(id="face", rect=list(PEDAL), height=.92, radius=30, color=EDGE, finish="satin", bevel=.11,
                      finish_opts=dict(bump=.08), jacks=[[-1, 440], [1, 440]]),
                 dict(id="deck", rect=list(DECK), height=.52, radius=24, color=EDGE, finish="satin", bevel=.07, finish_opts=dict(bump=.08))]
    sc = stomp3d.Scene(slabs=slabs, styles=styles, camera=dict(zoom=.945, dist=58.0, sy=-.004), lens_off=(84, 26, 24),
                       fader_strips=1 if page == "" else 0, key=.92)
    pr = sc.print
    if page == "more":
        more_print(pr, sc)
    else:
        pedal_print(pr, sc, 1 if page == "bass" else 0)
        deck_print(pr, sc)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=RIM, key=(46, 46, 50))
    labels = [(w["cx"], w["cy"], w["label"]) for w in widgets if w.get("label")]
    knob_labels(pr, labels)
    return sc


# ---- page 2: the sweep picture ------------------------------------------------------------------------------------------
SCREEN = (586, 40, 968, 588)
AXIS_TOP, AXIS_BOT = 158, 462                  # flat y of the highest / lowest Start / Stop
START_X, STOP_X = 716, 842
TIME_X, TIME_Y = (682, 910), 534


def more_print(pr, sc):
    silk(pr, (MORE_BOX[0] + 11, MORE_BOX[1] + 11, MORE_BOX[0] + MORE_BOX[2] - 11, MORE_BOX[1] + MORE_BOX[3] - 11), 18)
    column_frame(pr, MORE_COLS[0], "SWEEP")
    column_frame(pr, MORE_COLS[1], "MORE")
    d = pr.d
    x0, y0, x1, y1 = SCREEN
    d.rounded_rectangle([x0, y0, x1, y1], radius=10, fill=(10, 10, 14), outline=(150, 150, 156), width=2.0)
    pr.text((x0 + 22, y0 + 30), "FILTER SWEEP", SEMI, 24, PRINT, track=2.0, anchor="lm")
    pr.text(((x0 + x1) / 2, y0 + 62), "jumps to START, then glides to STOP", MED, 19, DIM, track=.4)
    with pr.layer(opacity=.20) as ld:
        for k in range(11):
            y = AXIS_BOT - (AXIS_BOT - AXIS_TOP) * k / 10
            ld.line([(START_X + 16, y), (STOP_X - 16, y)], fill=PRINT + (255,), width=1.2 if k % 5 == 0 else .7, caps=False)
    for x in (START_X, STOP_X):
        d.line([(x, AXIS_TOP), (x, AXIS_BOT)], fill=(96, 96, 104), width=3.0)
    for y, t in ((AXIS_TOP, "HIGH"), (AXIS_BOT, "LOW")):
        pr.text(((START_X + STOP_X) / 2, y + (-18 if t == "HIGH" else 18)), t, MED, 18, DIM, track=3.0)
    d.line([(TIME_X[0], TIME_Y), (TIME_X[1], TIME_Y)], fill=(96, 96, 104), width=3.0)
    pr.text((x0 + 22, TIME_Y), "TIME", SEMI, 20, PRINT, track=2.0, anchor="lm")
    pr.text((TIME_X[1] + 18, TIME_Y), "3 s", MED, 18, DIM, track=.6, anchor="lm")
