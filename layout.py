"""Digamma's single-screen app layout for the stock FruitBasket SDK."""

import copy
import os
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(os.environ["FRUITBASKET"]) / "sdk/layout"))
from phonekit import App, ui
from phonekit.game import find, kid, named, set_bool, text

from theme_art import PHONE_ICON, PHONE_HEIGHT, PHONE_WIDTH, PANEL_GRID, SP_GRID, skin_pieces, write_art
from ps5_wallpaper import wallpaper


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
             ui.rect("TileSurface", ACCENT if primary else BLACK, radius=14, alpha=94 if primary else 79),
             *children,
         ], ui.FILL(m=(6, 6, 6, 6)))],
        ui.LP(width, height), ui.page_link(page),
    )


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
        line("ControlRow1", size=29, slot=3, width=710, height=76, align="CENTER", wrap=True, rich=True),
        line("ControlRow2", size=29, slot=4, width=710, height=76, align="CENTER", wrap=True, rich=True),
        line("AudioShortcut", size=28, slot=2, width=710, height=54, align="CENTER", color=ACCENT),
    ], ui.LP(ha="HALIGN_CENTER", m=(0, 15, 0, 0)), padding=0)
    hint = ui.panel(
        "ControllerOverlay", [ui.rect("HintBackdrop", BLACK, radius=20, alpha=94), information],
        ui.LP(798, 290, ha="HALIGN_CENTER", va="VALIGN_BOTTOM", m=(0, 0, 0, 24)),
    )
    return show_when(hint, ui.INT(6), 1)


def tools_card():
    # No focusable elements on the live page. The app handles the pad and
    # uses the same indices for the status caption and the focus indicator.
    items = [
        ui.image("ToolsSky", sky, ui.FILL(), fill=True),
        ui.rect("ToolsShade", BLACK, alpha=52),
        ui.panel("ToolsPreview", [
            ui.rect("PreviewBack", BLACK, radius=18),
            ui.image("SlotImage", thumbnail, ui.CENTER(316, 316)),
        ], ui.LP(322, 224, m=(54, 211, 0, 0))),
        ui.label("ToolsTitle", "Game tools", lp=ui.LP(756, 86, m=(54, 55, 0, 0)),
                 color=INK, size=60, halign="LEFT"),
        ui.label("SlotInformation", " ", lp=ui.LP(390, 216, m=(410, 214, 0, 0)),
                 binding=ui.bind_text(ui.TEXT(1)), size=32, color=INK, wrap=True, halign="LEFT"),
    ]
    items.append(ui.label("ToolsGame", " ", lp=ui.LP(756, 60, m=(54, 136, 0, 0)),
                        binding=ui.bind_text(ui.TEXT(0)), size=33, color=INK, ellipsis=True))
    for i, slot in enumerate((6, 7, 8, 9, 2, 3)):
        row_items = [ui.rect("ToolBody", BLACK, radius=22, alpha=78),
                     ui.rect("ToolFocus", ACCENT, radius=22,
                             binding=ui.bind_alpha(ui.INT(0), {i: 40}, default=0)),
                     ui.rect("ToolMark", INK, radius=4, lp=ui.LP(8, 58, m=(0, 23, 0, 0)),
                             binding=ui.bind_alpha(ui.INT(0), {i: 100}, default=0)),
                     line("ToolLabel", slot=slot, width=686, height=88, size=34)]
        if i == 4:
            row_items.append(ui.meter("ToolsVolume", 330, 13, color=INK,
                                      binding=ui.bind_meter(ui.INT(5), ui.INT(1)),
                                      lp=ui.LP(330, 13, ha="HALIGN_RIGHT", va="VALIGN_CENTER", m=(0, 0, 38, 0))))
        items.append(ui.panel("Tool%d" % i, row_items, ui.LP(756, 104, m=(54, 478+119*i, 0, 0))))
    items.append(ui.panel("ToolHints", [
        ui.rect("ToolHintsBack", BLACK, radius=22, alpha=80),
        line("ToolActions", slot=4, size=31, height=146, width=706, wrap=True, align="CENTER", rich=True),
    ], ui.LP(756, 172, m=(54, 1220, 0, 0))))
    return show_when(ui.panel("GameTools", items, ui.FILL()), ui.INT(6), 2)


def shell_images(preview=False):
    for group, grid, base, shape in (("", PANEL_GRID, 100, 1), ("SP", SP_GRID, 110, 2)):
        states = {shape: 100} if preview else {base+n: 100 for n in range(6)}
        prefix = ("SkinPreview" if preview else "Shell") + group
        tiles = []
        for i, (x, y, side) in enumerate(grid):
            if preview:
                x, y, side = 564 + x // 6, 8 + round(y / 6), side // 6
            tiles.append(ui.image(f"{prefix}{i}", skin_tiles[i], ui.LP(side, side, m=(x, y, 0, 0))))
        # A single alpha binding per whole skin avoids the phone's limit of
        # 32 bindings to any one value. Keep every texture initialized.
        layer = ui.panel(f"Deck{prefix}", tiles, ui.FILL(),
                         binding=ui.bind_alpha(ui.INT(2), states, default=0))
        layer[3].insert(2, ui.AI("Alpha", 0))
        yield layer


def gameplay_canvas():
    # Mode = 100 + 10 * layout + scale, where scale 0 waits for the
    # first frame, 1..4 are integer multiples and 5 means aspect fit.
    layers = [ui.rect("GameplayBlack", BLACK), *shell_images()]
    for group, base, center, scales, side in (
            ("Themed", 100, 389, (2, 3, 4), 826),
            ("SP", 110, 328, (1, 2, 3), 656),
            ("Plain", 120, PHONE_HEIGHT // 2, (2, 3, 4), 856)):
        for scale in scales:
            w = scale * 256
            layers.append(gameplay_image(f"Integer{group}{scale}", display, w, center - w // 2,
                                         {base+scale: 100}))
        layers.append(gameplay_image(f"Fit{group}", display, side, center - side // 2, {base+5: 100}))
    layers.extend([
        ui.panel("GameplayMessage", [
            line("GameplayStatus", size=32, slot=5, width=770, height=104, align="CENTER", wrap=True),
        ], ui.LP(PHONE_WIDTH, 110, ha="HALIGN_CENTER", m=(0, 30, 0, 0))),
        controls_card(), tools_card(),
    ])
    return show_when(ui.panel("GameplayCanvas", layers, ui.FILL()), ui.PAGE(), PLAY_PAGE)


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
        backdrop = ui.image("MenuWallpaper", sky, ui.FILL(), fill=True)
        backdrop[3].insert(2, copy.deepcopy(kid(named(tree, "RECT_Background"), "DependencyLayoutParams")))
        background = named(tree, "RECT_Background")
        children.insert(children.index(background) + 1, backdrop)
        children.append(canvas)
        return top, tree


app = DigammaLayout(
    name="Digamma", slug="digamma", glyph="audio_play", icon=PHONE_ICON, version="0.4.4",
    header_color=INK, description="Game Boy, GBA, NES, SNES and Genesis games on the iFruit phone",
    changes="Fix Settings navigation, refresh the palm icon and support all skins on compat17 HD",
    parents={PLAY_PAGE: ui.UP, SETTINGS_PAGE: 0}, keep_circle=(PLAY_PAGE,),
)

# Use the launcher artwork as the initial live picture until a game starts.
display = app.picture(PHONE_ICON, 256, 0.5, slot="display")
skin_tiles = [app.picture(art, 128, slot=f"shell{i}") for i, art in enumerate(skin_pieces("pocket-black"))]
sky = app.picture(wallpaper(0), 128, slot="wallpaper")
thumbnail = app.picture(Image.new("RGBA", (128, 128)), 128, slot="thumbnail")


def section_title(name, title, slot=None):
    return ui.panel(name + "Bar", [
        ui.rect(name + "Tint", BLACK, radius=20, alpha=76),
        line(name, title, size=43, slot=slot, width=WIDTH - 54, height=80),
    ], ui.LP(WIDTH, 88, ha="HALIGN_CENTER"))


def system_tile(index):
    title, count_slot = SYSTEMS[index]
    return page_tile(f"System{index}", FIRST_LIBRARY_PAGE + index, 375, 131, [
        ui.label("SystemName", title, lp=ui.LP(331, 50, m=(22, 14, 0, 0)), color=INK,
                 size=36, halign="LEFT", fit=True),
        ui.label("CartridgeCount", "0", lp=ui.LP(152, 49, m=(22, 66, 0, 0)), color=ACCENT,
                 size=35, halign="LEFT", binding=ui.bind_text(ui.TEXT(count_slot))),
    ])


def settings_row(event, button):
    # The phone steps between navigable groups. Give each control its own
    # group and release Left/Right as soon as the Settings page loses focus.
    button[3].insert(button[3].index(kid(button, "Name")),
                     ui.bind_if("BehaviorSet.Behaviors.adjust.Enabled", ui.FPAGE(), SETTINGS_PAGE))
    return ui.stack("Nav_" + event, [button], ui.LP(ha="HALIGN_CENTER"),
                    padding=0, behaviors=[ui.nav(None)])


def setting(event, title, slot):
    button = ui.panel("BTN_" + event, [
        ui.rect("SettingFocus", style="WIDGET_FOCUS_ADORNMENT", radius=22,
                binding=ui.focus_binding()),
        ui.rect("SettingBody", BLACK, radius=16, alpha=84, lp=ui.FILL(m=(6, 6, 6, 6))),
        ui.label("SettingValue", title, lp=ui.CENTER(WIDTH - 104, 59), color=INK, size=34,
                 halign="LEFT", fit=True, binding=ui.bind_text(ui.TEXT(slot))),
        line("StepArrow", "›", size=40, align="RIGHT", width=WIDTH - 58, height=62),
    ], ui.LP(WIDTH, 84, ha="HALIGN_CENTER"),
        [ui.focusable(), ui.selectable(ui.event(event)), ui.adjustable(event)])
    return settings_row(event, button)


def volume_row():
    event = "DIGAMMA_VOLUME"
    slider = ui.slider("Volume", event, "Volume", ui.INT(5), ui.INT(1), w=WIDTH, size=31, d=46,
                       binding=ui.bind_text(ui.TEXT(9)), value_color=INK, lp=ui.LP(WIDTH, 143))
    kid(slider, "Children")[3].insert(0, ui.rect("VolumeBack", BLACK, radius=18, alpha=82))
    return settings_row(event, slider)


def resume_tile():
    tile = page_tile("ResumeGame", PLAY_PAGE, WIDTH, 80, [
        ui.label("ResumeTitle", "Quick Resume", lp=ui.CENTER(WIDTH - 60, 64), color=BLACK, size=34,
                 ellipsis=True, binding=ui.bind_text(ui.TEXT(7)))
    ], primary=True, highlighted=False)
    return show_when(row("ResumeRow", tile), ui.INT(1), 1)


def notice(name):
    return show_when(
        ui.panel(
            name,
            [ui.rect("NoticeBack", BLACK, radius=18, alpha=82), line(f"{name}Text", size=31, width=706, slot=5, height=88, wrap=True)],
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
        section_title("LibraryHeading", "Cartridge library"),
        notice("LibraryNotice"),
        resume_tile(),
        *(row(f"Systems{index // 2}", system_tile(index), system_tile(index + 1))
          for index in range(0, len(SYSTEMS), 2)),
        row("LibraryActions", settings, ui.button("DIGAMMA_REFRESH", "Refresh", 252, 80, size=30, radius=18)),
    ], ui.LP(), padding=14)


@app.page(SETTINGS_PAGE)
def settings_page():
    preview = ui.panel("SkinPreview", [
        ui.rect("PreviewBody", BLACK, radius=22, alpha=85),
        ui.label("PreviewTitle", "Gameplay skin", lp=ui.LP(448, 65, m=(32, 30, 0, 0)),
                 color=INK, size=36, halign="LEFT"),
        ui.label("PreviewDetail", "Left or right to change. Add PNGs to the skins folder.",
                 lp=ui.LP(475, 129, m=(32, 94, 0, 0)), color=MUTED, size=29, wrap=True, halign="LEFT"),
        *shell_images(preview=True),
    ], ui.LP(WIDTH, 272, ha="HALIGN_CENTER"))
    return ui.stack("SettingsPage", [
        section_title("SettingsHeading", "Settings"), notice("SettingsNotice"),
        setting("DIGAMMA_STYLE", "Menu style", 7),
        setting("DIGAMMA_THEME", "Game skin", 0), preview,
        setting("DIGAMMA_SCALING", "Scale", 1),
        setting("DIGAMMA_OUTPUT", "Video", 2),
        setting("DIGAMMA_BUTTONS", "Buttons", 3),
        setting("DIGAMMA_SPEED", "Fast-forward", 8),
        volume_row(),
        setting("DIGAMMA_AUDIO", "Game audio", 4),
        setting("DIGAMMA_AUDIO_ROUTE", "Output", 6),
    ], ui.LP(), padding=8)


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
        section_title("SystemHeading", "Games", 7),
        ui.panel("Range", [ui.rect("RangeTint", BLACK, radius=18, alpha=72),
            line("CartridgeRange", size=30, slot=5, width=706, height=82, wrap=True)], ui.LP(WIDTH, 86)),
        row("LibraryPaging",
            ui.button("DIGAMMA_PREV", "Previous", 244, 72, size=28, radius=18),
            ui.button("DIGAMMA_NEXT", "Next", 244, 72, size=28, radius=18),
            ui.button("DIGAMMA_REFRESH", "Refresh", 244, 72, size=28, radius=18)),
        *(cartridge(index) for index in range(ROW_COUNT)),
        show_when(row("StartRow", start), ui.INT(1), 1),
        ui.panel("PlayGuide", [
            ui.rect("GuideTint", BLACK, radius=18, alpha=78),
            line("GameShortcuts", "R3   Game tools     /     Hold R3   Fast-forward~n~L3 + R3   Switch Circle between B and Back",
                 size=29, width=WIDTH - 38, height=102, wrap=True, rich=True, align="CENTER"),
        ], ui.LP(WIDTH, 108)),
    ], ui.LP(), padding=13)


@app.page(PLAY_PAGE)
def play():
    return ui.panel("GameplayPlaceholder", [], ui.FILL())


for page in range(FIRST_LIBRARY_PAGE, SETTINGS_PAGE):
    app.page(page)(system_library)


if __name__ == "__main__":
    app.main()
    write_art(Path(sys.argv[1] if len(sys.argv) > 1 else "build") / "ps5_art.h")
