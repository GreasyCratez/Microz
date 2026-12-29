"""bent_spec.py - Microz's BENT page: what goes on the thistle board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The bends:
  STARVE   a pot in the supply rail            -> the stages sag: a lower ceiling, lopsided clipping
  DIVIDE   a bodge wire on the flip-flop       -> the sub octave miscounts and drops to other divisions
  LEAK     a leaky capacitor in the filter     -> the sweep drifts and wobbles
  FINGER   two brass body contacts             -> the filter moves as if touched, with hum
  BLEED    a wire from the trigger to the sound-> the sweep control voltage leaks into the output
  COLD     a cold solder joint                 -> random drop-outs
  DIODES   three positions for the clipper pair: Si (factory), Ge, LED
  BEND     the toggle that switches it all in (down = the stock sound, bit for bit)
Thistle solder mask, a microscope in the copper, REV GC-171. The mask and the mascot are registered here, not in
bent_board.py, so that file stays identical in every plugin. Q-Links in columns: left Starve, Divide, Leak, Finger; right
Bleed, Cold, Diodes, BEND.
"""

import math

import bent_board as bb

bb.MASKS.setdefault("thistle", dict(sub=(44, 36, 62), pour=(132, 118, 164), hi=(148, 134, 180), hi2=(172, 160, 204),
                                    hatch=(164, 150, 196), panel=(34, 28, 50), line=(244, 240, 252), dim=(222, 214, 240),
                                    edge=(24, 18, 38), bevel=(156, 144, 188)))

# ---- the mascot: a friendly mouse (micro-sized) --------------------------------------------------------------
_mascot_mask = bb.mascot_mask


def _mouse_mask(kind, x, y, s=1.0):
    if kind != "mouse":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)

    def ell(cx, cy, rx, ry, fill=255):
        bb._ell(d, x + cx * s, y + cy * s, rx * s, ry * s, fill)

    def line(p, q, w, fill=255):
        d.line(bb.pts([(x + p[0] * s, y + p[1] * s), (x + q[0] * s, y + q[1] * s)]), fill=fill, width=max(1, int(bb.P(w * s))))

    for side in (-1, 1):
        ell(side * 58, -46, 40, 40)                                    # ears
    ell(0, 10, 68, 58)                                                 # head
    for side in (-1, 1):
        ell(side * 62, -50, 22, 22, 0)                                 # inner ear
        ell(side * 25, -2, 9, 12, 0)                                   # eyes
        ell(side * 22, -6, 3, 4)                                       # their shine
        for dy0, dy1 in ((26, 14), (36, 38), (46, 62)):                # whiskers
            line((side * 24, dy0), (side * 108, dy1), 3.5, 0 if dy0 == 36 else 255)
            line((side * 62, (dy0 + dy1) / 2), (side * 108, dy1), 3.5)
    ell(0, 30, 13, 9, 0)                                               # nose
    line((0, 38), (0, 46), 4, 0)
    line((-16, 50), (0, 46), 4, 0)
    line((16, 50), (0, 46), 4, 0)                                      # smile
    return m, [], []


bb.mascot_mask = _mouse_mask

# ---- the two-column layout (registered into the shared board at import) -----------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
Y1 = (430, 130)       # the codec crystal
U3 = (470, 300)       # delay RAM
U5 = (420, 470)       # supply regulator
BC = (470, 560)       # body contacts (centre)
U2 = (760, 120)       # the DSP
JK = (870, 300)       # the output jack (bodge wire to the input)
JI = (700, 300)       # the input jack
D1 = (850, 450)       # clipper pair
D2 = (850, 500)
U1 = (712, 532)       # the trigger amplifier


def parts(d, lyr):
    _ = lyr
    bb.crystal(d, Y1[0], Y1[1], "32.768")
    bb.silk_text(d, (Y1[0] - 24, Y1[1] - 34), "Y1", 13)
    bb.trimpot(d, Y1[0] + 80, Y1[1] - 8, 26, 25)
    bb.silk_text(d, (Y1[0] + 66, Y1[1] - 44), "VR1", 12)
    bb.ceramic(d, Y1[0] + 40, Y1[1] + 36, 9, "22p")
    bb.dip(d, U3[0], U3[1], 18, 150, 46, ["CD4013", "DIVIDER"], print_size=13)
    bb.silk_text(d, (U3[0] - 80, U3[1] - 36), "U3", 13)
    bb.dip(d, U5[0], U5[1], 8, 90, 36, ["REG", "9V"], print_size=12)
    bb.silk_text(d, (U5[0] - 50, U5[1] - 30), "U5", 13)
    bb.electrolytic(d, U5[0] + 90, U5[1] + 6, 14, "470u")
    bb.electrolytic(d, U5[0] + 130, U5[1] + 6, 11, "100u")
    bb.body_contact(d, BC[0] - 24, BC[1])
    bb.body_contact(d, BC[0] + 24, BC[1])
    bb.silk_text(d, (BC[0], BC[1] + 28), "CLK NET", 11, anchor="mm")
    bb.dip(d, U2[0], U2[1], 28, 210, 56, ["CA3080", "FILTER"], print_size=14)
    bb.silk_text(d, (U2[0] - 108, U2[1] - 40), "U2", 14)
    bb.dip(d, U1[0], U1[1], 20, 160, 44, ["LM358", "TRIGGER"], print_size=13)
    bb.silk_text(d, (U1[0] - 104, U1[1] - 6), "U1", 13)
    # the in / out jacks (pads) and the clipper pair
    for k, (jx, jy, nm) in enumerate(((JI[0], JI[1], "IN"), (JK[0], JK[1], "OUT"))):
        d.ellipse([bb.P(jx - 15), bb.P(jy - 15), bb.P(jx + 15), bb.P(jy + 15)], fill=(190, 190, 196), outline=(40, 40, 46), width=bb.PW(1.4))
        d.ellipse([bb.P(jx - 6), bb.P(jy - 6), bb.P(jx + 6), bb.P(jy + 6)], fill=(30, 30, 36))
        bb.silk_text(d, (jx, jy + 28), nm, 12, anchor="mm")
    bb.glass_diode(d, D1[0], D1[1], (212, 138, 42), (30, 30, 30), 44, 14)
    bb.glass_diode(d, D2[0], D2[1], (212, 138, 42), (30, 30, 30), 44, 14)
    bb.silk_text(d, (D1[0] - 40, D1[1] - 18), "D1", 12)
    bb.silk_text(d, (D2[0] - 40, D2[1] + 20), "D2", 12)
    bb.resistor(d, 770, 830, 400)
    bb.silk_text(d, (800, 380), "ATTACK", 11, anchor="mm")


PRODUCT = "Microz"
TABS = ["SYNTH", "MORE", "BENT"]
ACTIVE = 2
DEMO = {"Starve": (0.3, "3.0"), "Divide": (0.6, "6.0"), "Leak": (0.45, "4.5"), "Finger": (0.2, "2.0"),
        "Bleed": (0.35, "3.5"), "Cold": (0.0, "0.0"), "Diodes": (1, ""), "Bend": (1, "")}

SPEC = dict(
    mask="thistle",
    title="MICROZ",
    rev="REV GC-171",
    mascot=("mouse", 668, 425, 0.9),
    seed=171,
    top=[
        dict(kind="knob", param="Starve", name="Starve", pad_dx=LPAD, to=(Y1[0] - 36, Y1[1]),
             path=bb.route_hv(lpad(0), (Y1[0] - 36, Y1[1]))),
        dict(kind="knob", param="Divide", name="Divide", pad_dx=LPAD, to=(U3[0] - 76, U3[1]),
             path=bb.route_hv(lpad(1), (U3[0] - 76, U3[1]))),
        dict(kind="knob", param="Leak", name="Leak", pad_dx=LPAD, to=(U5[0] - 46, U5[1]),
             path=bb.route_hv(lpad(2), (U5[0] - 46, U5[1]))),
        dict(kind="knob", param="Finger", name="Finger", pad_dx=LPAD, to=(BC[0] - 40, BC[1]),
             path=bb.route_hv(lpad(3), (BC[0] - 40, BC[1]))),
    ],
    bottom=[
        dict(kind="knob", param="Bleed", name="Bleed", pad_dx=RPAD, to=(U2[0] + 106, U2[1]),
             path=bb.route_hv(rpad(0), (U2[0] + 106, U2[1]))),
        dict(kind="knob", param="Cold", name="Cold", pad_dx=RPAD, to=(JK[0] + 16, JK[1]),
             path=bb.route_hv(rpad(1), (JK[0] + 16, JK[1]))),
        dict(kind="seg", param="Diodes", name="Diodes", options=["SI", "GE", "LED"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(Y1[0] + 30, Y1[1]), (Y1[0] + 30, 200), (606, 200), (606, 332), (548, 332), (548, U1[1]), (U1[0] - 80, U1[1])],
        [(JI[0], JI[1] + 15), (JI[0], 350), (780, 350), (780, U1[1] - 12), (U1[0] + 80, U1[1] - 12)],   # input -> trigger
        [(U1[0] + 80, U1[1] + 8), (796, U1[1] + 8), (796, 240), (U2[0] - 40, 240), (U2[0] - 40, U2[1] + 28)],
        [(U3[0] + 76, U3[1]), (560, U3[1]), (560, 200), (U2[0] - 70, 200), (U2[0] - 70, U2[1] + 28)],   # RAM <-> DSP
        [(U2[0] + 60, U2[1] + 28), (U2[0] + 60, 230), (JK[0], 230), (JK[0], JK[1] - 15)],          # DSP -> output
        [(D1[0] + 22, D1[1]), (900, D1[1]), (900, D2[1]), (D2[0] + 22, D2[1])],
        [(D1[0] - 22, D1[1]), (800, D1[1]), (800, 420), (800, 400)],
        [(U5[0] + 46, U5[1]), (U5[0] + 80, U5[1])],
    ],
    parts=parts,
    tape=[(575, 222, 54, 14, 24, 5)],
    wires=[
        ((U3[0] - 40, U3[1] - 24), (U3[0] - 30, 250), (U3[0] + 20, 252), (U3[0] + 44, U3[1] - 24), (240, 200, 40)),      # BIT ROT: data lines
        ((JK[0] - 12, JK[1] + 4), (780, 360), (720, 362), (JI[0] + 12, JI[1] + 4), (60, 160, 236)),                       # LOOPBACK: out -> in
        ((BC[0] - 24, BC[1] - 10), (368, 520), (368, 250), (Y1[0] - 4, Y1[1] + 16), (236, 236, 236)),            # FINGER -> clock net
    ],
    leads=[((U2[0] + 80, U2[1] + 28), (U2[0] + 120, 190), 60, 110, (220, 40, 40), 50),                                     # DROPOUT: cold joint lead
           ((D2[0] + 20, D2[1]), (D2[0] + 70, D2[1] - 10), 0, 180, (230, 230, 230), 40)],
    glue=[(Y1[0] + 80, Y1[1] + 20, 22, 14)],
    kapton=[(U2[0] - 40, U2[1] - 44, 40, 16, -8, 21)],
    sticker=(896, 388),
    notes=[
        (344, 60, "starve the rail", 19, -3),
        (322, 372, "make it miscount", 19, 3),
        (468, 428, "leaky cap", 19, -2),
        (486, 520, "touch the net", 19, 2),
        (876, 80, "cv bleed", 20, -4),
        (766, 340, "cold joint", 19, 3),
        (832, 528, "ge / led", 19, -3),
    ],
    arrows=[[(470, 528), (452, 540), (440, 548)]],
    skulls=[(628, 150, 11)],
    stars=[(340, 520), (932, 256)],
    tag=(552, 58),
    legend=(602, 577),
)
