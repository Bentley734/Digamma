"""Digamma menu backgrounds built from compat17's native rectangles."""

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


def _glass(c, dark):
    tint = LAVENDER if dark else SKY
    # Offset the inner disc to leave a bright arc along the upper rim.
    c.disc(tint, 15, 571, 299, 280)
    c.disc(BLUE, 12 if dark else 29, 282, 774, 276)
    for x, y, r, color in ((719, 214, 96, tint), (245, 1171, 231, BLUE), (592, 1263, 256, tint)):
        c.disc(WHITE, 40, x, y, r)
        c.disc(BLACK, 89 if dark else 76, x+2, y+4, r-5)
        c.disc(color, 24 if dark else 53, x+2, y+4, r-5)
        c.disc(WHITE, 58, x-r//2, y-r//2, r//16)


def _coast(c, pink, night):
    highlight = PINK if pink else AMBER
    # Stepped sky, waterline and reflections stay visible below the menu.
    for y, tone in ((495, LAVENDER), (895, PINK), (1140, RED if pink else AMBER), (1280, highlight)):
        c.rect(tone, 9 if night else 36, 0, y, 864, 1536-y)
    if night:
        c.disc(WHITE, 95, 489, 1273, 59)
        c.disc(BLACK, 97, 511, 1256, 54)
        for x, y, r in ((402, 1222, 3), (567, 1326, 4), (714, 160, 3), (798, 199, 5)):
            c.disc(WHITE, 88, x, y, r)
    else:
        c.disc(highlight, 28, 489, 1297, 136)
        c.disc(WHITE, 92, 489, 1297, 93)
        for y, w in ((1316, 192), (1334, 174), (1355, 154)):
            c.rect(highlight, 95, 489-w//2, y, w, 6)
    c.rect(BLACK, 63 if night else 43, 0, 1370, 864, 166)
    for i, (dx, w) in enumerate(((0, 94), (22, 70), (-15, 140))):
        c.rect(WHITE if night else highlight, 74-14*i, 489+dx-w//2, 1390+i*44, w, 6, 2)


def _palm(c, x, y, unit, lean):
    # A shared pixel silhouette for the four coastal styles. Each pair
    # describes one horizontal run (offset from the trunk, length).
    crown = (
        ((-3, 2), (2, 2)),
        ((-2, 2), (1, 2)),
        ((-5, 3), (-1, 3), (3, 3)),
        ((-6, 13),),
        ((-7, 2), (-3, 7), (6, 2)),
        ((-4, 3), (2, 3)),
        ((-5, 2), (4, 2)),
        ((-5, 1), (5, 1)),
    )
    for row, runs in enumerate(crown):
        for offset, width in runs:
            c.rect(BLACK, 100, x+offset*unit, y+row*unit, width*unit, unit+1)
    top = y + 5*unit
    for i in range(3):
        start = top + (1536-top)*i//3
        end = top + (1536-top)*(i+1)//3
        c.rect(BLACK, 100, x+lean*i, start, unit, end-start)


def menu_background(compact=False):
    # Keep all eight fallback colors opaque. On hosts with a dedicated
    # picture the color is needed only until the matching upload is ready.
    bases = ((WHITE, LAVENDER, 3), (BLACK, BLACK, 0),
             (BLACK, BLUE, 45), (BLACK, LAVENDER, 12),
             (AMBER if compact else BLUE, PINK if compact else LAVENDER, 40),
             (PINK, RED, 26), (BLACK, BLUE, 18), (BLACK, PINK, 16))
    layers = []
    for index, (base, tint, alpha) in enumerate(bases):
        c = Canvas(f"Style{index}")
        c.rect(base)
        if alpha:
            c.rect(tint, alpha)
        if not compact:
            if index in (2, 3):
                _glass(c, index == 3)
            elif index >= 4:
                _coast(c, pink=index in (5, 7), night=index >= 6)
        layer = ui.panel(c.name, c.items, ui.FILL(), binding=ui.bind_if("Visible", ui.INT(2), index))
        set_bool(layer, "Visible", index == 0)
        layers.append(layer)

    if not compact:
        palms = Canvas("CoastPalms")
        _palm(palms, 158, 1176, 18, -8)
        _palm(palms, 728, 1237, 14, 6)
        layer = ui.panel(palms.name, palms.items, ui.FILL(),
                         binding=ui.bind_alpha(ui.INT(2), {i: 100 for i in range(4, 8)}, default=0))
        layer[3].insert(2, ui.AI("Alpha", 0))
        layers.append(layer)
    return ui.panel("MenuWallpaper", layers, ui.FILL())
