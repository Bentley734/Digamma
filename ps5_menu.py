"""Menu components for official FruitBasket."""

import copy

from phonekit import ui
from phonekit.game import find, kid, named, set_bool, set_text, text


BLACK, WHITE = "COLOR_PURE_BLACK", "COLOR_PURE_WHITE"
BLUE = "COLOR_PHONE_OS_BLUE"
MUTED = "COLOR_TEXT_LIGHT_EMPHASIS_MEDIUM"
HEADING = "WIDGET_HEADER_TEXT"
BADGES = ("COLOR_VALUE_POSITIVE", "COLOR_THEME_ACCENT_SECONDARY", "COLOR_PURPLE",
          "COLOR_VALUE_NEGATIVE", "COLOR_VALUE_WARNING", BLUE)
STYLES = ("iPhone", "iPhone Dark", "Liquid Glass", "Liquid Glass Dark",
          "Golden Hour", "Vice Pink", "Golden Hour Dark", "Vice Pink Dark")
ICON_NAMES = ("Match theme", *STYLES)


def box(x, y, w, h):
    return ui.LP(w, h, ha="HALIGN_LEFT", m=(x, y, 0, 0))


def icon_atlas():
    """Pack eight thumbnails into one texture, leaving cell zero for Auto."""
    from PIL import Image
    from theme_art import PC_STYLES, launcher_image

    sheet = Image.new("RGBA", (128, 128))
    for n, key in enumerate(PC_STYLES, 1):
        tile = launcher_image(key).resize((34, 34), Image.Resampling.LANCZOS)
        sheet.paste(tile, (5 + n % 3 * 42, 5 + n // 3 * 42))
    return sheet


def icon_picker(atlas):
    """The whole grid is one adjustable row, ordered left to right."""
    content = [
        ui.rect("IconBackdrop", "COLOR_BACKGROUND_XDARK", radius=24, alpha=91),
        ui.label("IconHeading", "App icon", HEADING, lp=box(32, 20, 400, 46),
                 color=MUTED, size=32, halign="LEFT"),
        ui.label("IconHelp", "Restart FruitBasket to apply", lp=box(32, 136, 459, 44),
                 color=MUTED, size=29, halign="LEFT", fit=True),
    ]
    for i, title in enumerate(ICON_NAMES):
        x, y = 520 + i % 3 * 63, 8 + i // 3 * 63
        choice = ui.panel(f"IconChoice{i}", [
            ui.label("IconName", title, HEADING, lp=box(32, 65, 448, 68),
                     color=WHITE, size=44, halign="LEFT", fit=True),
            ui.rect("IconRing", WHITE, radius=30, lp=box(x, y, 60, 60)),
        ], ui.FILL(), binding=ui.bind_if("Visible", ui.INT(0), i))
        set_bool(choice, "Visible", i == 0)
        content.append(choice)
    content.extend([
        ui.image("IconGrid", atlas, box(517, 5, 192, 192)),
        ui.rect("IconMatch", BLUE, radius=25, lp=box(525, 13, 50, 50)),
        ui.label("AutoLabel", "Auto", lp=box(527, 26, 46, 25), color=WHITE, size=20,
                 halign="CENTER", fit=True),
    ])
    return content


def surface(name, labels, field, radius=24):
    # FruitBasket can map an integer to opacity but cannot bind text colors.
    # Switch only the face of the card so focus and input stay on one control.
    ink = copy.deepcopy(labels)
    for node in find(ink, lambda n: n[1] in ("Name", "Color")):
        if node[1] == "Name":
            set_text(node, "Light" + text(node))
        elif text(node) == MUTED:
            set_text(node, "COLOR_GRAY_XDARK")
        elif text(node) == WHITE:
            set_text(node, "COLOR_TEXT_DARK_EMPHASIS_HIGH")
    light = {0: 100, 4: 100}
    paper = ui.panel("Light" + name, [
        ui.rect("Paper", WHITE, radius=radius), *ink,
    ], ui.FILL(), binding=ui.bind_alpha(field, light, default=0))
    paper[3].insert(2, ui.AI("Alpha", 0))
    return [ui.rect(name + "Surface", "COLOR_GRAY_XXDARK", radius=radius, alpha=84), *labels, paper]


def menu_button(event, width, height, content):
    # Keep the SDK's select behavior and ring, replacing just its opaque fill.
    button = ui.button(event, "", width, height, radius=32)
    inner = kid(named([button], "PAN_Inner"), "Children")[3]
    inner[:] = content
    return button


def launch_layer(background, texture, field, code):
    """One full-screen still, drawn last and only while Home is on screen."""
    binding = ui.bind_alpha(field, {code: 100}, default=0)
    kid(binding, "LinkRequests")[3].append(ui.bool_link("Visible", ui.PAGE(), 0))
    layer = ui.image("LaunchSplash", texture, ui.FILL(), binding=binding)
    kid(layer, "SpecializedLayoutParams")[3].append(ui.V("Stretch", "FILL"))
    layer[3].insert(2, ui.AI("Alpha", 0))
    layer[3].insert(2, copy.deepcopy(kid(background, "DependencyLayoutParams")))
    return layer


def library_focus(tree):
    """Give the first visible action the host's delayed home-page focus."""
    # The SDK has already put its entry hint on Game Boy. Keep that fallback
    # and add the same hint on Resume, never targeting a hidden button.
    named(tree, "ResumeGameFocus")[3].insert(2, ui.focus_binding())
    resume = named(tree, "ResumeRow_P0")
    behaviors = kid(kid(resume, "BehaviorSet"), "Behaviors")[3]
    ui.take_flag(behaviors[0])
    focus, binding = ui.focus_on_enter([0])
    behaviors.append(focus)
    kid(kid(resume, "BindingSet"), "LinkRequests")[3].extend(kid(binding, "LinkRequests")[3])
    # Gate only the entry hints. Both rows still accept normal D-pad input.
    for row, available in ((resume, 1), (named(tree, "Systems0_P0"), 0)):
        links = kid(kid(row, "BindingSet"), "LinkRequests")[3]
        links.append(ui.bool_link("BehaviorSet.Behaviors.setFocus.Enabled", ui.INT(1), available))


def menu_chrome(tree):
    # A pale focus ring disappears on iPhone and Golden Hour cards.
    for style in find(tree, lambda n: n[1] == "Style" and text(n) == "WIDGET_FOCUS_ADORNMENT"):
        style[1] = "Color"
        set_text(style, BLUE)
    # The brand sits directly on the wallpaper, like the PC app. Keep the
    # SDK header row so the scrollable pages and gameplay grid stay put.
    set_bool(named(tree, "RECT_Header"), "Visible", False)
    set_bool(named(tree, "TXT_Header"), "Visible", False)
    logo = [
        ui.rect("Pad", BLUE, radius=15, lp=box(0, 6, 61, 35)),
        ui.rect("LeftGrip", BLUE, radius=10, lp=box(0, 22, 18, 26)),
        ui.rect("RightGrip", BLUE, radius=10, lp=box(43, 22, 18, 26)),
        ui.rect("PadH", WHITE, radius=1, lp=box(8, 21, 17, 5)),
        ui.rect("PadV", WHITE, radius=1, lp=box(14, 15, 5, 17)),
        ui.rect("PadA", WHITE, radius=4, lp=box(45, 15, 8, 8)),
        ui.rect("PadB", WHITE, radius=4, lp=box(35, 23, 8, 8)),
        ui.label("Brand", "Digamma", HEADING, lp=box(78, 0, 300, 58), color=WHITE, size=42, halign="LEFT"),
        ui.label("LightBrand", "Digamma", HEADING, lp=box(78, 0, 300, 58),
                 color="COLOR_TEXT_DARK_EMPHASIS_HIGH", size=42, halign="LEFT",
                 binding=ui.bind_if("Visible", ui.INT(6), 0)),
    ]
    grid = kid(named(tree, "GRD_Content"), "Children")[3]
    grid.append(ui.panel("BrandLockup", logo, box(58, 40, 380, 58)))


def headline(name, title, width, *, slot=None, caption=None):
    """White on the shaded artwork, dark on the light iPhone wallpaper."""
    def labels(prefix, color):
        items = [ui.label(prefix + name, title, HEADING, lp=box(8, 0, width, 92),
                          color=color, size=74, halign="LEFT", fit=True,
                          binding=ui.bind_text(ui.TEXT(slot)) if slot is not None else None)]
        if caption:
            label, field = caption
            items.append(ui.label(prefix + label, " ", lp=box(9, 98, width, 86),
                                  color=color, size=35, halign="LEFT", wrap=True,
                                  binding=ui.bind_text(ui.TEXT(field))))
        return items

    return [*labels("", WHITE), ui.panel("Light" + name + "Ink",
            labels("Light", "COLOR_TEXT_DARK_EMPHASIS_HIGH"), ui.FILL(),
            binding=ui.bind_if("Visible", ui.INT(6), 0))]


def badge(index):
    """Six console silhouettes built from phone primitives, in the PC color order."""
    tint = BADGES[index]
    parts = [ui.rect("BadgeTile", tint, radius=22)]

    def piece(x, y, w, h, color=WHITE, radius=1):
        parts.append(ui.rect(f"Piece{len(parts)}", color, radius=radius, lp=box(x, y, w, h)))

    def cross(x, y):
        piece(x-8, y-3, 16, 6, tint)
        piece(x-3, y-8, 6, 16, tint)

    def dot(x, y):
        piece(x-4, y-4, 8, 8, tint, 4)

    if index < 2:
        piece(20, 10, 42, 61, radius=6 if index == 0 else 12)
        piece(26, 17, 30, 25, tint, 3 if index == 0 else 6)
        if index == 1:
            piece(30, 21, 10, 4, radius=2)
        cross(32, 54)
        dot(46, 57)
        dot(55, 50)
    elif index == 2:
        piece(6, 20, 70, 42, radius=20)
        piece(30, 26, 22, 30, tint, 4)
        cross(18, 41)
        dot(61, 46)
        dot(68, 36)
    elif index == 3:
        piece(7, 21, 68, 40, radius=5)
        cross(21, 41)
        for x in (34, 42):
            piece(x, 45, 6, 4, tint, 2)
        dot(55, 45)
        dot(66, 45)
    elif index == 4:
        piece(7, 21, 68, 33, radius=15)
        for x in (6, 37):
            piece(x, 24, 39, 39, radius=19)
        cross(22, 42)
        for x, y in ((50, 42), (59, 33), (59, 51), (68, 42)):
            dot(x, y)
    else:
        piece(9, 20, 64, 31, radius=15)
        for x in (7, 49):
            piece(x, 26, 26, 37, radius=13)
        cross(21, 40)
        for x, y in ((47, 44), (57, 40), (67, 36)):
            dot(x, y)
    return ui.panel("ConsoleBadge", parts, box(26, 23, 82, 82))
