"""Shared phone menu components for both FruitBasket layout APIs."""

import copy

from phonekit import ui
from phonekit.game import find, kid, named, set_text, text


STYLES = ("iPhone", "iPhone Dark", "Liquid Glass", "Liquid Glass Dark",
          "Golden Hour", "Vice Pink", "Golden Hour Dark", "Vice Pink Dark")
BLACK, WHITE = "COLOR_PURE_BLACK", "COLOR_PURE_WHITE"
BLUE = "COLOR_PHONE_OS_BLUE"
BADGES = ("COLOR_VALUE_POSITIVE", "COLOR_THEME_ACCENT_SECONDARY", "COLOR_PURPLE",
          "COLOR_VALUE_NEGATIVE", "COLOR_VALUE_WARNING", BLUE)


def surface(name, labels, field, *, packed=False):
    # FruitBasket can map an integer to opacity but cannot bind text colors.
    # Switch only the face of the card so focus and input stay on one control.
    ink = copy.deepcopy(labels)
    for node in find(ink, lambda n: n[1] in ("Name", "Color")):
        if node[1] == "Name":
            set_text(node, "Light" + text(node))
        else:
            set_text(node, BLUE if text(node) == BADGES[0] else BLACK)
    light = {0: 100, 4: 100}
    if packed:  # Home and Settings can also display a notice on compat17.
        light.update({i + len(STYLES): 100 for i in (0, 4)})
    paper = ui.panel("Light" + name, [
        ui.rect("Paper", WHITE, radius=14), *ink,
    ], ui.FILL(), binding=ui.bind_alpha(field, light, default=0))
    paper[3].insert(2, ui.AI("Alpha", 0))
    return [ui.rect(name + "Surface", "COLOR_GRAY_XDARK", radius=14, alpha=69), *labels, paper]


def menu_button(event, width, height, content):
    # Keep the SDK's select behavior and ring, replacing just its opaque fill.
    button = ui.button(event, "", width, height, radius=20, content=content)
    inner = kid(named([button], "PAN_Inner"), "Children")[3]
    inner.remove(named(inner, "RECT_Bg"))
    return button


def launch_layer(background, texture, field, code):
    """One full-screen still, drawn last and only while Home is on screen."""
    binding = ui.bind_alpha(field, {code: 100}, default=0)
    kid(binding, "LinkRequests")[3].append(ui.bool_link("Visible", ui.PAGE(), 0))
    layer = ui.image("LaunchSplash", texture, ui.FILL(), binding=binding)
    # Both SDKs accept Stretch, but only the newer one has a fill keyword.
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
    named(tree, "RECT_Header")[3].insert(2, ui.AI("Alpha", 82))


def badge(index):
    """Compact system glyphs in the PC library's color order."""
    parts = [ui.rect("BadgeTile", BADGES[index], radius=14)]

    def piece(x, y, w, h, color=WHITE, radius=1):
        parts.append(ui.rect(f"Piece{len(parts)}", color, radius=radius,
                             lp=ui.LP(w, h, ha="HALIGN_LEFT", m=(x, y, 0, 0))))

    if index < 2:  # vertical handhelds
        piece(14, 8, 26, 38, radius=5)
        piece(18, 12, 18, 16, BLACK, 2)
        piece(18, 34, 9, 3, BLACK)
        piece(21, 31, 3, 9, BLACK)
        piece(29, 35, 4, 4, BLACK, 2)
        piece(34, 32, 4, 4, BLACK, 2)
    else:
        piece(6, 15, 42, 24, radius=(11 if index != 3 else 3))
        if index in (2, 5):
            for x in (8, 34):
                piece(x, 27, 12, 15, radius=6)
        piece(10, 25, 11, 4, BLACK)
        piece(14, 21, 3, 12, BLACK)
        if index == 2:
            piece(22, 20, 12, 14, BLACK, 2)
        piece(36, 28, 5, 5, BLACK, 2)
        piece(41, 22, 5, 5, BLACK, 2)
    return ui.panel("ConsoleBadge", parts, ui.LP(54, 54, ha="HALIGN_LEFT", va="VALIGN_CENTER",
                                                m=(17, 0, 0, 0)))
