"""Digamma's single-screen app layout for the stock FruitBasket SDK."""

import copy
import os
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(os.environ["FRUITBASKET"]) / "sdk/layout"))
from phonekit import App, ui
from phonekit.game import find, kid, named, set_bool, text

from theme_art import PHONE_HEIGHT, PHONE_WIDTH, SKIN_TEXTURES, SKIN_TILE_TOPS, skin_pieces


ROOT = Path(__file__).resolve().parent
PLAY_PAGE = 1
FIRST_LIBRARY_PAGE = 2
SYSTEMS = (
    ("Game Boy", 0), ("Game Boy Color", 1), ("Game Boy Advance", 2),
    ("NES", 3), ("Super Nintendo", 4), ("Sega Genesis", 6),
)
SETTINGS_PAGE = FIRST_LIBRARY_PAGE + len(SYSTEMS)
ROW_COUNT = 5

WIDTH = 762
INK = "COLOR_PURE_WHITE"
MUTED = "COLOR_TEXT_LIGHT_EMPHASIS_MEDIUM"
SURFACE = "COLOR_GRAY_XDARK"
ACCENT = "COLOR_VALUE_POSITIVE"
BLACK = "COLOR_PURE_BLACK"

THEME_STRIDE = 2
VIDEO_STRIDE = 6
SCALE_STRIDE = 12
PLAY_STATE = 72
PLAY_SKIN_STRIDE = 36
PLAY_FIT_STRIDE = 72
INTEGER_SCALES = (2, 3, 4)
CONTROL_SLOTS = (3, 4, 8, 9, 7)   # the controls overlay's rows (app.c show_controls)


def show_when(widget, path, value, op=None):
    widget[3].insert(2, ui.bind_if("Visible", path, value, op))
    set_bool(widget, "Visible", False)
    return widget


def line(name, title=" ", *, size=35, color=INK, width=WIDTH, height=60,
         align="LEFT", slot=None, wrap=False, rich=False, margins=None):
    return ui.label(
        name, title, "WIDGET_SUBHEADER_TEXT",
        ui.LP(width, height, ha="HALIGN_CENTER", va="VALIGN_CENTER", m=margins),
        color=color, size=size, halign=align, wrap=wrap, ellipsis=not wrap, rich=rich,
        binding=ui.bind_text(ui.TEXT(slot)) if slot is not None else None,
    )


def row(name, *children, gap=12):
    return ui.stack(name, list(children), ui.LP(ha="HALIGN_CENTER"), horizontal=True,
                    padding=gap, behaviors=[ui.row_nav()])


def page_tile(name, page, width, height, children, *, primary=False, highlighted=True):
    return ui.panel(
        name,
        [ui.rect(f"{name}Focus", style="WIDGET_FOCUS_ADORNMENT", radius=18,
                 binding=ui.focus_binding() if highlighted else None),
         ui.panel("TileInterior", [
             ui.rect("TileSurface", ACCENT if primary else SURFACE, radius=12),
             *children,
         ], ui.FILL(m=(6, 6, 6, 6)))],
        ui.LP(width, height), ui.page_link(page),
    )


def rendered_states(themes, *, scales=INTEGER_SCALES, first_frame=(1,), skin=(0, 1), fit=(0,)):
    return {
        PLAY_STATE + video * VIDEO_STRIDE + theme * THEME_STRIDE + ready
        + SCALE_STRIDE * (scale - INTEGER_SCALES[0])
        + PLAY_SKIN_STRIDE * artwork + PLAY_FIT_STRIDE * fitted: 100
        for video in range(2) for theme in themes for ready in first_frame
        for scale in scales for artwork in skin for fitted in fit
    }


def gameplay_image(name, texture, width, top, states):
    image = ui.image(
        name, texture,
        ui.LP(width, width, ha="HALIGN_CENTER", m=(0, top, 0, 0)),
        binding=ui.bind_alpha(ui.INT(2), states, default=0),
    )
    image[3].insert(2, ui.AI("Alpha", 0))
    return image


def controls_card():
    information = ui.stack("ControlLabels", [
        line("CartridgeTitle", size=37, slot=0, width=720, height=60, align="CENTER"),
        # One plain line per row (app.c show_controls): wrapped rich text came out a few letters wide in the game
        *[line(f"ControlRow{i + 1}", size=30, slot=slot, width=740, height=48, align="CENTER")
          for i, slot in enumerate(CONTROL_SLOTS)],
        line("AudioShortcut", size=29, slot=2, width=740, height=52, align="CENTER", color=ACCENT),
    ], ui.LP(ha="HALIGN_CENTER", m=(0, 16, 0, 0)), padding=0)
    hint = ui.panel(
        "ControllerOverlay", [ui.rect("HintBackdrop", BLACK, radius=20, alpha=94), information],
        ui.LP(798, 60 + 48 * len(CONTROL_SLOTS) + 52 + 40, ha="HALIGN_CENTER", va="VALIGN_BOTTOM", m=(0, 0, 0, 24)),
    )
    return show_when(hint, ui.INT(6), 1)


def gameplay_canvas():
    layers = [ui.rect("GameplayBlack", BLACK)]
    for theme, tiles in enumerate(skins):
        for tile, (texture, top) in enumerate(zip(tiles, SKIN_TILE_TOPS)):
            states = rendered_states((theme,), first_frame=(0, 1), skin=(1,), fit=(0, 1))
            layers.append(gameplay_image(f"Skin{theme}Tile{tile}", texture, PHONE_WIDTH, top, states))
    for group, themes, center in (("Themed", (0, 1), 440), ("Plain", (2,), PHONE_HEIGHT // 2)):
        for scale in INTEGER_SCALES:
            side = scale * 256
            states = rendered_states(themes, scales=(scale,))
            layers.append(gameplay_image(f"Integer{group}{scale}", display, side, center - side // 2, states))
    for group, themes, center in (("Themed", (0, 1), 400), ("Plain", (2,), PHONE_HEIGHT // 2)):
        side = 840
        states = rendered_states(themes, fit=(1,))
        layers.append(gameplay_image(f"Fit{group}", display, side, center - side // 2, states))
    layers.extend([
        ui.panel(
            "GameplayMessage",
            [line("GameplayStatus", size=32, slot=5, width=770, height=104, align="CENTER", wrap=True)],
            ui.LP(PHONE_WIDTH, 110, ha="HALIGN_CENTER", m=(0, 30, 0, 0)),
        ),
        controls_card(),
        show_when(ui.panel("ExitHint", [line("ExitHintText", "Hold L1 for controls   L1 + R3 Exit", size=26, color=MUTED,
                                             width=770, height=44, align="CENTER")],
                           ui.LP(PHONE_WIDTH, 50, ha="HALIGN_CENTER", va="VALIGN_BOTTOM", m=(0, 0, 0, 18))), ui.INT(6), 0),
    ])
    canvas = show_when(ui.panel("GameplayReady", layers, ui.FILL()), ui.INT(2), PLAY_STATE, "GREATER_EQUAL")
    return show_when(ui.panel("GameplayCanvas", [canvas], ui.FILL()), ui.PAGE(), PLAY_PAGE)


class DigammaLayout(App):
    def _single_screen(self, pages):
        top, tree = super()._single_screen(pages)
        # A Resume tile is conditional, so don't use it as the boot focus.
        named(tree, "ResumeGameFocus")[3].insert(2, ui.focus_binding())

        # The gameplay canvas spans both grid rows. Menu pages keep the SDK scrolling content.
        grid = named(tree, "GRD_Content")
        children = kid(grid, "Children")[3]
        children[:] = [
            element for element in children
            if not find([element], lambda node: node[1] == "Name" and text(node) == "GameplayPlaceholder")
        ]
        canvas = gameplay_canvas()
        canvas[3].insert(2, copy.deepcopy(kid(named(tree, "RECT_Background"), "DependencyLayoutParams")))
        children.append(canvas)
        return top, tree


app = DigammaLayout(
    name="Digamma", slug="digamma", glyph="audio_play", icon=str(ROOT / "icon.webp"), version="0.3.4",
    header_color=INK, description="Game Boy, GBA, NES, SNES and Genesis games on the iFruit phone",
    changes="New Digamma home and store icon",
    parents={PLAY_PAGE: ui.UP, SETTINGS_PAGE: 0}, keep_circle={PLAY_PAGE},
)

# The cropped artwork: the gameplay still (slot zero, the live picture) and the home icon (its own, FruitBasket 0.2.5)
with Image.open(ROOT / "icon.webp") as source:
    icon = source.convert("RGBA")
visible = icon.getchannel("A").point(lambda value: 255 if value >= 128 else 0).getbbox()
icon = icon.crop(visible)
app.icon_src = icon
display = app.picture(icon, 256, 0.5, slot="display")
skins = [
    [app.picture(artwork, 128, tex=texture) for texture, artwork in zip(textures, skin_pieces(theme))]
    for theme, textures in SKIN_TEXTURES.items()
]


def system_tile(index):
    title, count_slot = SYSTEMS[index]
    return page_tile(f"System{index}", FIRST_LIBRARY_PAGE + index, 375, 131, [
        ui.label("SystemName", title, lp=ui.LP(331, 50, m=(22, 14, 0, 0)), color=INK,
                 size=36, halign="LEFT", fit=True),
        ui.label("CartridgeCount", "0", lp=ui.LP(152, 49, m=(22, 66, 0, 0)), color=ACCENT,
                 size=35, halign="LEFT", binding=ui.bind_text(ui.TEXT(count_slot))),
    ])


def setting(event, title, slot):
    value = ui.label(
        "SettingValue", title, lp=ui.CENTER(WIDTH - 56, 68), color=INK, size=38,
        halign="LEFT", fit=True, binding=ui.bind_text(ui.TEXT(slot)),
    )
    return row(f"SettingRow{event}", ui.button(event, title, WIDTH, 106, radius=18, content=value))


def resume_tile():
    tile = page_tile("ResumeGame", PLAY_PAGE, WIDTH, 80, [
        ui.label("ResumeTitle", "Resume game", lp=ui.CENTER(), color=BLACK, size=35)
    ], primary=True, highlighted=False)
    return show_when(row("ResumeRow", tile), ui.INT(1), 1)


def notice(name):
    return show_when(
        ui.panel(
            name,
            [line(f"{name}Text", size=31, slot=5, color=MUTED, height=88, wrap=True)],
            ui.LP(WIDTH, 88, ha="HALIGN_CENTER"),
        ),
        ui.INT(4), 1,
    )


@app.screen
def library_home():
    settings = page_tile("OpenSettings", SETTINGS_PAGE, 498, 80, [
        ui.label("SettingsTitle", "Settings", lp=ui.CENTER(), color=INK, size=35),
    ])
    return ui.stack("LibraryHome", [
        line("LibraryHeading", "Cartridge library", size=55, height=82),
        notice("LibraryNotice"),
        resume_tile(),
        *(row(f"Systems{index // 2}", system_tile(index), system_tile(index + 1))
          for index in range(0, len(SYSTEMS), 2)),
        row("LibraryActions", settings, ui.button("DIGAMMA_REFRESH", "Refresh", 252, 80, size=30, radius=18)),
    ], ui.LP(), padding=14)


@app.page(SETTINGS_PAGE)
def settings_page():
    return ui.stack("SettingsPage", [
        line("SettingsHeading", "Settings", size=52, height=82),
        notice("SettingsNotice"),
        setting("DIGAMMA_THEME", "Theme", 0),
        setting("DIGAMMA_SCALING", "Scale", 1),
        setting("DIGAMMA_OUTPUT", "Video", 2),
        setting("DIGAMMA_BUTTONS", "Buttons", 3),
        setting("DIGAMMA_AUDIO", "Sound", 4),
        setting("DIGAMMA_SPEED", "Fast forward", 6),
        setting("DIGAMMA_FAST_KEY", "L3", 7),
    ], ui.LP(), padding=14)


def cartridge(index):
    item = ui.button(
        f"DIGAMMA_CART{index}", "", WIDTH, 93, radius=18,
        content=line("CartridgeName", size=37, width=WIDTH - 70, slot=index, align="LEFT"),
    )
    return show_when(row(f"CartridgeRow{index}", item), ui.INT(0), index + 1, "GREATER_EQUAL")


def system_library():
    start = page_tile("StartGame", PLAY_PAGE, WIDTH, 82, [
        ui.label("StartText", "Play selected cartridge", lp=ui.CENTER(), color=BLACK, size=35)
    ], primary=True)
    return ui.stack("SystemLibrary", [
        line("SystemHeading", size=52, height=75, slot=7),
        line("CartridgeRange", size=30, slot=5, color=MUTED, height=90, wrap=True),
        row("LibraryPaging",
            ui.button("DIGAMMA_PREV", "Previous", 244, 72, size=28, radius=18),
            ui.button("DIGAMMA_NEXT", "Next", 244, 72, size=28, radius=18),
            ui.button("DIGAMMA_REFRESH", "Refresh", 244, 72, size=28, radius=18)),
        *(cartridge(index) for index in range(ROW_COUNT)),
        show_when(row("StartRow", start), ui.INT(1), 1),
    ], ui.LP(), padding=13)


@app.page(PLAY_PAGE)
def play():
    return ui.panel("GameplayPlaceholder", [], ui.FILL())


for page in range(FIRST_LIBRARY_PAGE, SETTINGS_PAGE):
    app.page(page)(system_library)


if __name__ == "__main__":
    app.main()
