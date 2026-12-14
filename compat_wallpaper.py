"""Digamma menu backgrounds built from compat17's native rectangles."""

import re

from phonekit import ui
from phonekit.game import set_bool


WHITE, BLACK = "COLOR_PURE_WHITE", "COLOR_PURE_BLACK"
BLUE, SKY = "COLOR_PHONE_OS_BLUE", "COLOR_THEME_ACCENT_SECONDARY"
PINK, LAVENDER = "COLOR_THEME_ACCENT_PRIMARY", "COLOR_PURPLE"
AMBER, RED = "COLOR_VALUE_WARNING", "COLOR_RED_BRIGHT"


class Canvas:
    def __init__(self, name):
        self.name = name
        self.items = []

    def rect(self, color, alpha=100, x=0, y=0, w=864, h=1536, radius=None):
        layout = ui.LP(w, h, ha="HALIGN_LEFT", m=(x, y, 0, 0))
        self.items.append(ui.rect(f"{self.name}_{len(self.items)}", color, radius=radius,
                                  lp=layout, alpha=alpha if alpha < 100 else None))

    def disc(self, color, alpha, x, y, r):
        self.rect(color, alpha, x-r, y-r, 2*r, 2*r, r)

    def glow(self, color, x, y, radius, layers, alpha):
        for i in range(layers):
            self.disc(color, alpha, x, y, radius * (1 - i / layers))


def _glass(c, dark):
    c.rect(BLACK)
    c.rect(BLUE, 10 if dark else 34)
    c.rect(LAVENDER if dark else SKY, 5)
    c.glow(LAVENDER if dark else BLUE, 578, 303, 280, 9, 5 if dark else 11)
    c.glow(BLUE, 282, 774, 276, 7, 4 if dark else 8)

    # Offset the inner disc slightly to leave a bright arc along the rim.
    def lens(x, y, r, tint):
        c.glow(tint, x, y, r+10, 4, 7)
        c.disc(tint, 32, x, y, r)
        c.disc(WHITE, 50, x, y, r-2)
        c.disc(BLACK, 91 if dark else 74, x+2, y+4, r-5)
        c.disc(tint, 14 if dark else 22, x+2, y+4, r-5)
        c.glow(tint, x+r*.25, y+r*.32, r*.58, 6, 7 if dark else 12)
        c.disc(WHITE, 44, x-r*.52, y-r*.57, r*.06)

    tint = LAVENDER if dark else SKY
    lens(719, 214, 96, tint)
    lens(245, 1171, 231, BLUE)
    lens(592, 1263, 256, tint)
    lens(230, 1403, 91, tint)


def _coast(c, pink, night):
    # Build the gradient from overlapping washes. Each new band blends with
    # the previous ones, leaving the upper sky darker behind the page title.
    c.rect(LAVENDER if pink else BLUE)
    c.rect(RED if pink else LAVENDER, 28)
    c.rect(BLACK, 87 if night else 35)
    for start, stop, tone, strength in (
        (120, 760, PINK if pink else LAVENDER, 4 if night else 10),
        (760, 1170, RED if pink else PINK, 3 if night else 14),
        (1170, 1370, PINK if pink else AMBER, 4 if night else 15),
    ):
        for i in range(9):
            y = start + (stop-start) * i // 9
            c.rect(tone, strength, 0, y, 864, 1536-y)
    if night:
        c.rect(BLACK, 34)
    highlight = PINK if pink else AMBER
    c.glow(highlight, 518, 1284, 213, 8, 5 if night else 11)
    if night:
        c.disc(WHITE, 100, 518, 1262, 59)
        c.disc(highlight, 36, 518, 1262, 59)
        c.disc(BLACK, 97, 539, 1245, 54)
        c.disc(PINK if pink else LAVENDER, 28, 539, 1245, 54)
        for x, y, r in ((423, 1250, 3), (480, 1176, 4), (610, 1200, 3),
                        (363, 1291, 4), (615, 1310, 2), (645, 184, 4),
                        (714, 160, 3), (798, 199, 5), (751, 244, 3)):
            c.disc(WHITE, 88, x, y, r)
    else:
        c.disc(WHITE, 91, 518, 1297, 93)
        c.disc(AMBER, 21, 518, 1297, 93)
        for y, w in ((1316, 192), (1334, 174), (1355, 153)):
            c.rect(highlight, 95, 518-w/2, y, w, 6)
        c.glow(PINK if pink else AMBER, 725, 202, 132, 5, 6)

    # The waterline crosses the foot of the sun. Short, staggered highlights
    # leave a widening reflection between the foreground trees.
    c.rect(BLACK, 57 if night else 35, 0, 1370, 864, 166)
    c.rect(LAVENDER if pink else BLUE, 15, 0, 1370, 864, 166)
    for y in range(1390, 1536, 26):
        c.rect(BLACK, 18, 0, y, 864, 1536-y)
    for i, (offset, w) in enumerate(((0, 112), (-11, 75), (22, 64), (-15, 140),
                                      (39, 87), (-30, 119), (6, 187), (-28, 106))):
        c.rect(WHITE if night else highlight, 76-7*i, 518+offset-w/2, 1371+i*18, w, 5, 2)


# Horizontal runs keep the three pixel-art silhouettes small enough to share
# one layer across all four coastal styles, without borrowing any picture slots.
_CROWN = (
    "          ###           ##",
    "           ####      ####",
    "            ####    ####",
    "      ####    ###  ###   ####",
    "   #########  #######  #########",
    "  #### ######  ##### #####  #####",
    " ###   ## ####  ### ####  #    ###",
    " #    ##   ############## ##     #",
    "      #  #######  ######## #",
    "       #####  ######## #####",
    "      ####  #### ## #### ####",
    "     ### # ### # ##   ###  ###",
    "    ##  #  ##    ##   # ##  ##",
    "    #      ##    ##     ##   #",
    "           #     ##      #",
)


def _palm(c, x, y, unit, lean):
    for row, line in enumerate(_CROWN):
        for run in re.finditer("#+", line):
            left = run.start() - 18 if lean < 0 else 18 - run.end()
            c.rect(BLACK, 100, x + left*unit, y + row*unit, len(run[0])*unit, unit+1)
    top = y + 14*unit
    for i in range(12):
        u = i / 12
        center = x + lean*u*(2-u)
        half = unit * (1 + .75*u)
        start = top + (1536-top)*i//12
        end = top + (1536-top)*(i+1)//12
        c.rect(BLACK, 100, center-half, start, 2*half, end-start + (i < 11))


def menu_background():
    layers = []
    for index in range(8):
        c = Canvas(f"Style{index}")
        if index == 0:
            c.rect("COLOR_BACKGROUND_LIGHT")
            c.rect(WHITE, 48)
            c.rect(LAVENDER, 2)
        elif index == 1:
            c.rect(BLACK)
        elif index < 4:
            _glass(c, index == 3)
        else:
            _coast(c, pink=index in (5, 7), night=index >= 6)
        layer = ui.panel(c.name, c.items, ui.FILL(), binding=ui.bind_if("Visible", ui.INT(2), index))
        set_bool(layer, "Visible", index == 0)
        layers.append(layer)

    palms = Canvas("CoastPalms")
    _palm(palms, 159, 1174, 8, -56)
    _palm(palms, 299, 1294, 5, -39)
    _palm(palms, 730, 1201, 7, 63)
    layer = ui.panel(palms.name, palms.items, ui.FILL(),
                     binding=ui.bind_alpha(ui.INT(2), {i: 100 for i in range(4, 8)}, default=0))
    layer[3].insert(2, ui.AI("Alpha", 0))
    layers.append(layer)
    return ui.panel("MenuWallpaper", layers, ui.FILL())
