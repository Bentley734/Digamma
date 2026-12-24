"""Digamma's single-screen app layout for the stock FruitBasket SDK."""

import copy
import os
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(os.environ["FRUITBASKET"]) / "sdk/layout"))
from phonekit import App, ui
from phonekit.game import find, kid, named, set_bool, text

from ps5_menu import (BLUE, HEADING, badge, box, headline, icon_atlas, icon_picker, launch_layer,
                      library_focus, menu_button, menu_chrome, surface)
from theme_art import PHONE_HEIGHT, PHONE_WIDTH, launch_art, launcher_png, skin_layer, skin_lid, skin_pieces, write_art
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
SPLASH = 2  # Notice field is normally 0 or 1.
LOCKED = 3  # Play still gets the raw pad feed through phone_pad_state.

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
    face = ([ui.rect("TileSurface", "COLOR_BACKGROUND_XDARK", radius=24, alpha=92), *children] if primary else
            surface("Tile", children, ui.INT(6)))
    if name.startswith("System"):
        face.append(badge(int(name[6:])))
    return ui.panel(
        name,
        [ui.rect(f"{name}Focus", style="WIDGET_FOCUS_ADORNMENT", radius=32,
                 binding=ui.focus_binding() if highlighted else None),
         ui.panel("TileInterior", face, ui.FILL(m=(8, 8, 8, 8)))],
        ui.LP(width, height), ui.page_link(page),
        binding=ui.enabled_if((ui.INT(4), SPLASH, "LESS")),
    )


def gameplay_image(name, texture, width, top, states):
    image = ui.image(
        name, texture,
        ui.LP(width, width, ha="HALIGN_CENTER", m=(0, top, 0, 0)),
        binding=ui.bind_alpha(ui.INT(2), states, default=0),
    )
    image[3].insert(2, ui.AI("Alpha", 0))
    return image


CONTROL_SLOTS = (3, 4, 8, 9, 7)


def controls_card():
    # The held guide is a single card. Keep every system's mapping on one
    # line, including the longer six-button Genesis controls.
    items = [
        ui.rect("HintBackdrop", "COLOR_BACKGROUND_XDARK", radius=30, alpha=96),
        ui.label("GuideHeading", "Controls", HEADING, lp=box(34, 23, 210, 60),
                 color=INK, size=44, halign="LEFT"),
        ui.label("CartridgeTitle", " ", lp=box(248, 27, 466, 54), color=MUTED, size=30,
                 halign="RIGHT", ellipsis=True, binding=ui.bind_text(ui.TEXT(0))),
        ui.rect("GuideLine", INK, alpha=22, lp=box(34, 95, 680, 2)),
    ]
    for i, slot in enumerate(CONTROL_SLOTS):
        items.append(ui.label(f"ControlRow{i+1}", " ", lp=box(34, 113+49*i, 680, 48),
                              size=32, color=INK, halign="CENTER", fit=True, binding=ui.bind_text(ui.TEXT(slot))))
    items.extend([
        ui.rect("AudioKey", SURFACE, radius=17, lp=box(28, 376, 692, 65)),
        ui.label("AudioShortcut", " ", HEADING, lp=box(40, 386, 668, 46),
                 color="COLOR_THEME_ACCENT_SECONDARY", size=32, halign="CENTER", binding=ui.bind_text(ui.TEXT(2))),
    ])
    return show_when(ui.panel("ControllerOverlay", items, box(58, 1013, 748, 468)), ui.INT(6), 1)


def tools_card():
    # The application owns navigation during play. Explicit left anchors
    # keep the thumbnail, help and selection ring out of the text columns.
    dark = "COLOR_BACKGROUND_XDARK"
    items = [
        ui.image("ToolsSky", sky, ui.FILL(), fill=True),
        ui.rect("ToolsShade", BLACK, alpha=44),
        ui.label("ToolsTitle", "Game tools", HEADING, lp=box(58, 48, 748, 92),
                 color=INK, size=74, halign="LEFT"),
        ui.label("ToolsGame", " ", lp=box(60, 146, 744, 52), color=INK, size=34,
                 halign="LEFT", ellipsis=True, binding=ui.bind_text(ui.TEXT(0))),
        ui.panel("ToolsPreview", [
            ui.rect("PreviewBack", dark, radius=26, alpha=91),
            ui.rect("PreviewWindow", BLACK, radius=16, lp=box(20, 20, 316, 212)),
            ui.rect("EmptyCartridge", SURFACE, radius=9, lp=box(141, 85, 74, 82)),
            ui.rect("EmptySticker", "COLOR_GRAY_MID", radius=4, lp=box(151, 95, 54, 32)),
            ui.rect("EmptyPins", "COLOR_GRAY_MID", radius=2, lp=box(160, 151, 36, 5)),
            ui.image("SlotImage", thumbnail, box(20, -32, 316, 316)),
            ui.label("SlotInformation", " ", lp=box(366, 29, 350, 194), size=32, color=INK,
                     wrap=True, halign="LEFT", binding=ui.bind_text(ui.TEXT(1))),
        ], box(58, 225, 748, 252)),
    ]
    rows = (("Quick Resume", 6), ("Save slot 1", 7), ("Save slot 2", 8),
            ("Save slot 3", 9), ("Volume", 2), ("Fast-forward", 3))
    for i, (title, slot) in enumerate(rows):
        row_items = [
            ui.rect("ToolFocus", BLUE, radius=29, binding=ui.bind_alpha(ui.INT(0), {i: 100}, default=0)),
            ui.rect("ToolBody", dark, radius=22, lp=ui.FILL(m=(7, 7, 7, 7)), alpha=95),
            ui.rect("ToolMark", BLUE, radius=6, lp=box(26, 48, 12, 12),
                    binding=ui.bind_alpha(ui.INT(0), {i: 100}, default=0)),
            ui.label("ToolTitle", title, HEADING, lp=box(53, 25, 293, 58),
                     color=INK, size=36, halign="LEFT", fit=True),
            ui.label("ToolLabel", " ", lp=box(607 if i == 4 else 355, 25, 113 if i == 4 else 365, 58),
                     color=MUTED, size=33, halign="RIGHT", binding=ui.bind_text(ui.TEXT(slot))),
        ]
        if i == 4:
            row_items.append(ui.meter("ToolsVolume", 354, 16, color=BLUE,
                                      binding=ui.bind_meter(ui.INT(5), ui.INT(1)), lp=box(235, 46, 354, 16)))
        items.append(ui.panel(f"Tool{i}", row_items, box(51, 511 + 120*i, WIDTH, 108)))
    items.append(ui.panel("ToolHints", [
        ui.rect("ToolHintsBack", dark, radius=24, alpha=88),
        ui.label("ToolActions", " ", lp=box(27, 27, 694, 126), size=32, color=INK,
                 wrap=True, rich=True, halign="CENTER", binding=ui.bind_text(ui.TEXT(4))),
    ], box(58, 1266, 748, 169)))
    return show_when(ui.panel("GameTools", items, ui.FILL()), ui.INT(6), 2)


def shell_images(preview=False):
    # PS5 can draw descendants of transparent panels. Never attach two
    # arrangements of the same tiles to either the game or the preview.
    yield skin_layer("SkinPreview" if preview else "Shell", skin_tiles, lid, preview=preview)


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
        library_focus(tree)

        # The gameplay canvas spans both grid rows. Menu pages keep the SDK scrolling content.
        grid = named(tree, "GRD_Content")
        # The SDK leaves a raycast navigator above the live picture. Turn
        # that off together with the scroll viewers while Play owns input.
        gate = "BehaviorSet.Behaviors.navigable.Enabled"
        grid[3].insert(grid[3].index(kid(grid, "Name")),
                       ui.bind_if(gate, ui.INT(4), LOCKED, "NOT_EQUAL"))
        for page in (0, FIRST_LIBRARY_PAGE, SETTINGS_PAGE):
            viewer = named(tree, f"SV_Options_P{page}")
            links = kid(kid(viewer, "BindingSet"), "LinkRequests")[3]
            links.append(ui.bool_link(gate, ui.INT(4), LOCKED, "NOT_EQUAL"))
        children = kid(grid, "Children")[3]
        children[:] = [
            element for element in children
            if not find([element], lambda node: node[1] == "Name" and text(node) == "GameplayPlaceholder")
        ]
        menu_chrome(tree)
        canvas = gameplay_canvas()
        canvas[3].insert(2, copy.deepcopy(kid(named(tree, "RECT_Background"), "DependencyLayoutParams")))
        backdrop = ui.image("MenuWallpaper", sky, ui.FILL(), fill=True)
        backdrop[3].insert(2, copy.deepcopy(kid(named(tree, "RECT_Background"), "DependencyLayoutParams")))
        background = named(tree, "RECT_Background")
        children.insert(children.index(background) + 1, backdrop)
        children.append(canvas)
        children.append(launch_layer(background, display, ui.INT(4), SPLASH))
        return top, tree


OUTPUT = Path(sys.argv[1]) if __name__ == "__main__" and len(sys.argv) > 1 else Path("build")
app = DigammaLayout(
    name="Digamma", slug="digamma", glyph="audio_play", icon=launcher_png(OUTPUT), version="0.4.19",
    header_color=INK, description="Game Boy, GBA, NES, SNES and Genesis games on the iFruit phone",
    changes="Control lock turns off Digamma's phone menu navigation during gameplay. Change it in Settings under Buttons.",
    parents={PLAY_PAGE: ui.UP, SETTINGS_PAGE: 0}, keep_circle=(PLAY_PAGE,),
)

# FruitBasket restores the still when leaving Play. The launcher owns a
# separate icon slot, so this costs no extra textures or per-open uploads.
display = app.picture(launch_art(256), 256, slot="display")
skin_tiles = [app.picture(art, 128, slot=f"shell{i}") for i, art in enumerate(skin_pieces("pocket-black"))]
sky = app.picture(wallpaper(0), 128, slot="wallpaper")
thumbnail = app.picture(Image.new("RGBA", (128, 128)), 128, slot="thumbnail")
icons = app.picture(icon_atlas(), 128, slot="icons")
# The spare 256px mix texture is independent of the live screen and the
# gallery launcher. Its registered black still restores the flat bezel.
lid = app.picture(skin_lid(None), 256, tex="audio_mix_haitian", slot="lid")


def section_title(name, title, slot=None, *, caption=None):
    return ui.panel(name + "Bar", headline(name, title, WIDTH - 16, slot=slot, caption=caption),
                    ui.LP(WIDTH, 100 if caption is None else 185, ha="HALIGN_CENTER"))


def system_tile(index):
    title, count_slot = SYSTEMS[index]
    return page_tile(f"System{index}", FIRST_LIBRARY_PAGE + index, 375, 236, [
        ui.label("SystemName", title, HEADING, lp=box(26, 117, 311, 50), color=INK,
                 size=38, halign="LEFT", fit=True),
        ui.label("CartridgeCount", "0 games", lp=box(26, 164, 307, 46), color=MUTED,
                 size=33, halign="LEFT", binding=ui.bind_text(ui.TEXT(count_slot))),
        ui.label("OpenArrow", "›", lp=box(280, 26, 48, 68), color=MUTED,
                 size=54, halign="RIGHT"),
    ])


def settings_row(event, button):
    # The phone steps between navigable groups. Give each control its own
    # group and release Left/Right as soon as the Settings page loses focus.
    button[3].insert(button[3].index(kid(button, "Name")), ui.merge(
        ui.bind_if("BehaviorSet.Behaviors.adjust.Enabled", ui.FPAGE(), SETTINGS_PAGE),
        ui.bind_if("BehaviorSet.Behaviors.selectable.Enabled", ui.FPAGE(), SETTINGS_PAGE)))
    return ui.stack("Nav_" + event, [button], ui.LP(ha="HALIGN_CENTER"),
                    padding=0, behaviors=[ui.nav(None)])


def setting(event, title, slot):
    def value(name, label, binding):
        return ui.label(name, label, lp=box(281, 6, 340, 46), color=MUTED, size=34,
                        halign="RIGHT", ellipsis=True, binding=binding)

    if event == "DIGAMMA_LOCK":
        # Slot 2 contains the preview shape plus 4 when unlocked.
        labels = [value("LockOn", "On", ui.bind_if("Visible", ui.INT(2), 4, "LESS")),
                  value("LockOff", "Off", ui.bind_if("Visible", ui.INT(2), 4, "GREATER_EQUAL"))]
    else:
        labels = [value("SettingValue", " ", ui.bind_text(ui.TEXT(slot)))]
    button = ui.panel("BTN_" + event, [
        ui.rect("SettingFocus", style="WIDGET_FOCUS_ADORNMENT", radius=24,
                binding=ui.focus_binding()),
        ui.panel("SettingBody", surface("Setting", [
            ui.label("SettingTitle", title, HEADING, lp=box(32, 6, 243, 46), color=INK, size=34,
                     halign="LEFT", fit=True),
            *labels,
            ui.label("StepArrows", "‹   ›", HEADING, lp=box(642, 1, 74, 56), color=BLUE,
                     size=41, halign="RIGHT", fit=True),
        ], ui.INT(6), radius=17), ui.FILL(m=(7, 7, 7, 7))),
    ], ui.LP(WIDTH, 72, ha="HALIGN_CENTER"),
        [ui.focusable(), ui.selectable(ui.event(event)), ui.adjustable(event)])
    return settings_row(event, button)


def volume_row():
    event = "DIGAMMA_VOLUME"
    slider = ui.panel("BTN_Volume", [
        ui.rect("VolumeFocus", style="WIDGET_FOCUS_ADORNMENT", radius=28, binding=ui.focus_binding()),
        ui.panel("VolumeBody", [
            ui.rect("VolumeBack", "COLOR_BACKGROUND_XDARK", radius=21, alpha=91),
            ui.label("VolumeTitle", "Volume", HEADING, lp=box(32, 18, 155, 50), color=INK, size=34),
            ui.meter("METER_Volume", 395, 16, color=BLUE, binding=ui.bind_meter(ui.INT(5), ui.INT(1)),
                     lp=box(199, 31, 395, 16)),
            ui.label("TXT_Volume", " ", lp=box(610, 18, 105, 50), color=INK, size=34,
                     halign="RIGHT", binding=ui.bind_text(ui.TEXT(9))),
        ], ui.FILL(m=(7, 7, 7, 7))),
    ], ui.LP(WIDTH, 94, ha="HALIGN_CENTER"),
        [ui.focusable(), ui.selectable(ui.event(event)), ui.adjustable(event)])
    return settings_row(event, slider)


def icon_row():
    event = "DIGAMMA_ICON"
    button = menu_button(event, WIDTH, 218, icon_picker(icons))
    kid(kid(button, "BehaviorSet"), "Behaviors")[3].append(ui.adjustable(event))
    return settings_row(event, button)


def resume_tile():
    tile = page_tile("ResumeGame", PLAY_PAGE, WIDTH, 157, [
        ui.rect("PlayButton", BLUE, radius=44, lp=box(26, 26, 88, 88)),
        # A pixel-art play mark uses native shapes just like the console badges.
        *(ui.rect(f"PlaySlice{i}", INK, radius=2, lp=box(57 + i*6, 46 + i*4, 7, 48 - i*8))
          for i in range(6)),
        ui.label("ResumeTitle", "Quick Resume", HEADING, lp=box(141, 17, 570, 51),
                 color=INK, size=42, halign="LEFT"),
        ui.label("ResumeGameName", " ", lp=box(141, 74, 570, 52), color=MUTED, size=34,
                 halign="LEFT", ellipsis=True, binding=ui.bind_text(ui.TEXT(7))),
    ], primary=True, highlighted=False)
    return show_when(row("ResumeRow", tile), ui.INT(1), 1)


def notice(name):
    return show_when(
        ui.panel(
            name,
            [ui.rect("NoticeBack", BLACK, radius=18, alpha=82),
             line(f"{name}Text", size=31, width=686, slot=5, height=74, wrap=True)],
            ui.LP(WIDTH - 16, 94, ha="HALIGN_CENTER"),
        ),
        ui.INT(4), 1,
    )


def menu_action(event, width, height, content):
    # The tapped cartridge can still have focus when the live page opens.
    button = menu_button(event, width, height, content)
    button[3].insert(button[3].index(kid(button, "Name")),
                     ui.bind_if("BehaviorSet.Behaviors.selectable.Enabled", ui.INT(4), LOCKED, "NOT_EQUAL"))
    return button


def action(event, title, width, height):
    labels = [ui.label("ActionTitle", title, HEADING, lp=ui.CENTER(width - 40, 40), color=INK,
                       size=35, fit=True, halign="CENTER")]
    return menu_action("DIGAMMA_" + event, width, height, surface("Action", labels, ui.INT(6)))


@app.screen
def library_home():
    settings = page_tile("OpenSettings", SETTINGS_PAGE, 375, 105, [
        ui.label("SettingsTitle", "Settings", HEADING, lp=ui.CENTER(), color=INK, size=35),
    ])
    return ui.stack("LibraryHome", [
        section_title("LibraryHeading", "Library"),
        resume_tile(),
        notice("LibraryNotice"),
        *(row(f"Systems{index // 2}", system_tile(index), system_tile(index + 1))
          for index in range(0, len(SYSTEMS), 2)),
        row("LibraryActions", settings, action("REFRESH", "Refresh", 375, 105)),
    ], ui.LP(), padding=16)


@app.page(SETTINGS_PAGE)
def settings_page():
    preview = ui.panel("SkinPreview", [
        ui.rect("PreviewBody", "COLOR_BACKGROUND_XDARK", radius=24, alpha=91, lp=ui.FILL(m=(8, 0, 8, 0))),
        ui.label("PreviewTitle", "Controller preview", HEADING, lp=box(40, 49, 477, 62),
                 color=INK, size=40, halign="LEFT"),
        ui.label("PreviewDetail", "For custom skins, add PNG files to the skins folder.",
                 lp=box(40, 124, 464, 126), color=MUTED, size=31, wrap=True, halign="LEFT"),
        ui.rect("PreviewFrame", "COLOR_GRAY_MID", radius=9, lp=box(560, 4, 152, 264)),
        ui.rect("PreviewDisplay", BLACK, radius=5, lp=box(564, 8, 144, 256)),
        *shell_images(preview=True),
    ], ui.LP(WIDTH, 272, ha="HALIGN_CENTER"))
    return ui.stack("SettingsPage", [
        section_title("SettingsHeading", "Settings"), notice("SettingsNotice"),
        setting("DIGAMMA_STYLE", "Menu style", 7),
        icon_row(),
        setting("DIGAMMA_THEME", "Game skin", 0), preview,
        setting("DIGAMMA_SCALING", "Scale", 1),
        setting("DIGAMMA_OUTPUT", "Video", 2),
        setting("DIGAMMA_BUTTONS", "Buttons", 3),
        setting("DIGAMMA_LOCK", "Control lock", None),
        setting("DIGAMMA_SPEED", "Fast-forward", 8),
        setting("DIGAMMA_FAST_KEY", "L3", 6),
        setting("DIGAMMA_AUDIO", "Sound", 4),
        volume_row(),
    ], ui.LP(), padding=4)


def cartridge(index):
    labels = [ui.label("CartridgeName", " ", lp=box(104, 28, 610, 57), color=INK, size=38,
                       halign="LEFT", ellipsis=True, binding=ui.bind_text(ui.TEXT(index)))]
    game = surface("Cartridge", labels, ui.INT(6))
    game.extend([
        ui.rect("Cartridge", BLUE, radius=7, lp=box(30, 25, 51, 56)),
        ui.rect("CartridgeLabel", INK, radius=3, lp=box(37, 32, 37, 26)),
        ui.rect("CartridgePins", INK, radius=2, lp=box(44, 70, 23, 4)),
    ])
    item = menu_action(f"DIGAMMA_CART{index}", WIDTH, 122, game)
    return show_when(row(f"CartridgeRow{index}", item), ui.INT(0), index + 1, "GREATER_EQUAL")


def play_guide():
    parts = [ui.rect("GuideTint", "COLOR_BACKGROUND_XDARK", radius=24, alpha=87),
             ui.label("GameShortcuts", "In-game controls", HEADING, lp=box(32, 21, 640, 57),
                      color=INK, size=37, halign="LEFT")]
    for i, (key, action_name) in enumerate((("Hold L1", "Controls"), ("L3", "Fast-forward"),
                                            ("L1 + R3", "Exit game"), ("R3", "Game tools"))):
        x, y = 32 + i % 2 * 345, 93 + i // 2 * 71
        w = 130 if i % 2 == 0 else 78
        parts.extend([
            ui.rect("Keycap", "COLOR_GRAY_XDARK", radius=14, lp=box(x, y, w, 54)),
            ui.label("Key", key, HEADING, lp=box(x+5, y+8, w-10, 41), color="COLOR_THEME_ACCENT_SECONDARY",
                     size=31, halign="CENTER", fit=True),
            ui.label("Command", action_name, lp=box(x+w+18, y+6, 310-w, 44), color=INK,
                     size=32, halign="LEFT", fit=True),
        ])
    panel = ui.panel("PlayGuide", parts, ui.LP(WIDTH - 16, 246, ha="HALIGN_CENTER"))
    return show_when(panel, ui.INT(0), 1, "GREATER_EQUAL")


def system_library():
    return ui.stack("SystemLibrary", [
        section_title("SystemHeading", "Games", 7, caption=("CartridgeRange", 5)),
        row("LibraryPaging",
            action("PREV", "‹  Previous", 246, 96),
            action("NEXT", "Next  ›", 246, 96),
            action("REFRESH", "Refresh", 246, 96)),
        *(cartridge(index) for index in range(ROW_COUNT)),
        play_guide(),
    ], ui.LP(), padding=13)


@app.page(PLAY_PAGE)
def play():
    return ui.panel("GameplayPlaceholder", [], ui.FILL())


for page in range(FIRST_LIBRARY_PAGE, SETTINGS_PAGE):
    app.page(page)(system_library)


if __name__ == "__main__":
    app.main()
    write_art(OUTPUT / "ps5_art.h")
