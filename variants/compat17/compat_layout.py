"""Build a Digamma layout for the original or upgraded FruitBasket compat17 host."""

import argparse
import copy
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(os.environ["FRUITBASKET"]) / "sdk/layout"))
from phonekit import App, ui
from phonekit.game import find, kid, named, set_bool, set_text, text

from compat_wallpaper import menu_background
from ps5_menu import ICON_NAMES, STYLES, badge, compat_icon_picker, launch_layer, library_focus, menu_button, menu_chrome, surface
from theme_art import (PHONE_ICON, PHONE_HEIGHT, PHONE_WIDTH, COMPAT_GRID, PANEL_GRID, SP_GRID,
                       compat_skin_pieces, skin_layer, skin_pieces)


HD = False
WALLPAPER = False
SPLASH = 2 * len(STYLES)
if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", nargs="?")
    parser.add_argument("--hd", action="store_true", help="Use the upgraded host's nine replaceable tiles")
    parser.add_argument("--wallpaper", action="store_true", help="Use the HD host's dedicated menu texture")
    args = parser.parse_args()
    if args.wallpaper and not args.hd:
        parser.error("--wallpaper requires --hd")
    HD = args.hd
    WALLPAPER = args.wallpaper

PLAY_PAGE = 1
PLAY_START = 120
# The compat17 SDK supports eight pages. Each system tile supplies the
# selected system on focus, then Cross opens the shared cartridge browser.
LIBRARY_PAGE = 2
SETTINGS_PAGE = 3
SYSTEMS = ("Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "Super Nintendo", "Sega Genesis")
ROW_COUNT = 5
# The host matches the slug, exact texture keys, dimensions and order.
DISPLAY_TEXTURE = "audio_mix_haitian"
SKIN_TEXTURES = {
    "pocket-black": ("vehicle_weapon_rocket_off", "vehicle_weapon_lmg_off"),
    "atomic-purple": ("vehicle_weapon_minigun", "vehicle_weapon_rocket"),  # Atomic Pink
}
HD_TEXTURES = (*SKIN_TEXTURES["pocket-black"], *SKIN_TEXTURES["atomic-purple"],
               "vehicle_weapon_lmg", "vehicle_hook", "vehicle_hook_off", "vehicle_tow", "vehicle_tow_off")

WIDTH = 762
INK = "COLOR_PURE_WHITE"
MUTED = "COLOR_TEXT_LIGHT_EMPHASIS_MEDIUM"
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


def page_behaviors(page, focus_event=None):
    behaviors = ui.page_link(page)
    if focus_event:
        behaviors.insert(1, ui.ITEM("uiFocusedScriptEventBehavior", ui.V("Name", "focus"),
                                    ui.V("EventChannel", "CELLPHONE"),
                                    ui.V("HashParameter", ui.event(focus_event))))
    return behaviors


def page_tile(name, page, width, height, children, *, primary=False, highlighted=True, focus_event=None):
    behaviors = page_behaviors(page, focus_event)
    binding = None
    if WALLPAPER and name in ("ResumeGame", "System0"):
        # The two possible entry targets must ignore the launch press. HDW
        # has room for two more links on the status field, none on mode.
        binding = ui.bind_if("BehaviorSet.Behaviors.selectable.Enabled", ui.INT(0), -1, "NOT_EQUAL")
    face = ([ui.rect("TileSurface", ACCENT, radius=14, alpha=94), *children] if primary else
            surface("Tile", children, ui.INT(0), packed=True))
    if name.startswith("System"):
        face.append(badge(int(name[6:])))
    return ui.panel(
        name,
        [ui.rect(f"{name}Focus", style="WIDGET_FOCUS_ADORNMENT", radius=18,
                 binding=ui.focus_binding() if highlighted else None),
         ui.panel("TileInterior", face, ui.FILL(m=(6, 6, 6, 6)))],
        ui.LP(width, height), behaviors, binding=binding,
    )


def mode_image(name, texture, layout, states):
    image = ui.image(name, texture, layout, binding=ui.bind_alpha(ui.INT(2), states, default=0))
    image[3].insert(2, ui.AI("Alpha", 0))
    return image


def overlay_cards():
    # On HD a transparent parent can leave the guide's text and background
    # visible. Use an exact Visible condition on each non-textured card.
    # The three ranges mirror show_overlay() in app.c.
    modes = (("", 0), ("Panel", 12), ("SP", -3)) if HD else (("", 0),)
    for prefix, base in modes:
        for offset, card in enumerate((controls_card(), tools_card()), 1):
            if prefix:
                for name in find([card], lambda node: node[1] == "Name"):
                    set_text(name, prefix + text(name))
            yield show_when(card, ui.INT(1), base + offset)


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
    return hint


def tools_card():
    # The app owns the cursor on this page. No extra phone navigation targets.
    details = ui.stack("ToolDetails", [
        line("ToolsTitle", "Game tools", size=44, height=70, width=700, align="CENTER"),
        line("ToolsGame", slot=0, size=31, height=56, width=700, align="CENTER", color=MUTED),
        ui.panel("SelectedTool", [
            ui.rect("SelectedBack", "COLOR_GRAY_XDARK", radius=18),
            ui.stack("ToolValues", [
                line("ToolName", slot=2, size=38, height=66, width=660, align="CENTER", color=ACCENT),
                line("ToolValue", slot=1, size=33, height=98, width=660, align="CENTER", wrap=True),
            ], ui.CENTER(), padding=0),
        ], ui.LP(706, 186, ha="HALIGN_CENTER")),
        line("ToolActions", slot=3, size=30, width=704, height=100, wrap=True, rich=True, align="CENTER"),
        line("ToolNavigation", slot=4, size=29, width=704, height=92, wrap=True, rich=True,
             align="CENTER", color=MUTED),
    ], ui.CENTER(), padding=8)
    card = ui.panel("GameTools", [
        ui.rect("ToolsBackdrop", BLACK, radius=22, alpha=97), details,
    ], ui.LP(798, 596, ha="HALIGN_CENTER", va="VALIGN_BOTTOM", m=(0, 0, 0, 30)))
    return card


def frame_states(themes, scales, ready=(0, 1)):
    # 0..15 = menus, 120 = starting. Odd values identify the classic theme or
    # HD shape modulo six. Adding 36 acknowledges the skin without changing it.
    return {PLAY_START + 2 * theme + 1 + 6 * scale + 36 * painted: 100
            for theme in themes for scale in scales for painted in ready}


def shell_images():
    if HD:
        for shape, grid, scales in ((0, PANEL_GRID, (2, 3, 4, 5)), (1, SP_GRID, (1, 2, 3, 5))):
            states = frame_states((shape,), scales, ready=(1,))
            deck = skin_layer(f"Shell{shape}_", skin_tiles, grid, states)
            # Both layouts must exist at boot for the SDK to initialize the
            # textures. A separate Visible guard excludes the other geometry
            # on Play, even if a child image ignores inherited Alpha.
            deck[3][deck[3].index(kid(deck, "LayoutParams"))] = ui.LP(PHONE_WIDTH, PHONE_HEIGHT, ha="HALIGN_LEFT")
            links = kid(kid(deck, "BindingSet"), "LinkRequests")[3]
            links.append(ui.bool_link("Visible", ui.INT(1), 11, "LESS_EQUAL") if shape else
                         ui.bool_link("Visible", ui.INT(1), 0, "GREATER_EQUAL"))
            yield deck
    else:
        for theme, pair in enumerate(skin_tiles):
            states = frame_states((theme,), range(2, 6), ready=(1,))
            yield skin_layer(f"Shell{theme}_", pair, COMPAT_GRID, states)


def gameplay_textures():
    # Keep images initialized during page transitions. Each skin group
    # and live frame has its own mode gate beneath the Play page gate.
    images = list(shell_images())
    if HD:
        # Hide the borrowed placeholders until a complete deck is painted.
        images.append(ui.rect("WaitingForSkin", BLACK,
                              binding=ui.bind_if("Visible", ui.INT(2), PLAY_START + 36, "LESS_EQUAL")))
    groups = [("Themed", (0,) if HD else (0, 1), 389, 826, (2, 3, 4, 5)),
              ("Plain", (2,), PHONE_HEIGHT // 2, 856, (2, 3, 4, 5))]
    if HD:
        groups.append(("SP", (1,), 328, 656, (1, 2, 3, 5)))
    for group, themes, center, fit, scales in groups:
        for scale in scales:
            side = fit if scale == 5 else scale * 256
            name = f"Fit{group}" if scale == 5 else f"Integer{group}{scale}"
            layout = ui.LP(side, side, ha="HALIGN_CENTER", m=(0, center - side // 2, 0, 0))
            images.append(mode_image(name, display, layout, frame_states(themes, (scale,))))
    textures = ui.panel("GameplayTextures", images, ui.FILL(),
                        binding=ui.bind_alpha(ui.PAGE(), {PLAY_PAGE: 100}, default=0))
    textures[3].insert(2, ui.AI("Alpha", 0))
    return textures


def play_layer(name, children):
    # Keep the opaque backdrop and HUD out of the menu's draw tree, even
    # before the first model update. Each Visible binding checks one condition.
    active = show_when(ui.panel(name + "Active", children, ui.FILL()), ui.INT(2), PLAY_START, "GREATER_EQUAL")
    return show_when(ui.panel(name + "Page", [active], ui.FILL()), ui.PAGE(), PLAY_PAGE)


def gameplay_canvas():
    return ui.panel("GameplayCanvas", [
        play_layer("Backdrop", [ui.rect("GameplayBlack", BLACK)]),
        gameplay_textures(),
        play_layer("Hud", [notice("GameplayMessage", top=30), *overlay_cards()]),
    ], ui.FILL())


class DigammaLayout(App):
    def _single_screen(self, pages):
        top, tree = super()._single_screen(pages)
        library_focus(tree)

        # The gameplay canvas spans both grid rows. Menu pages keep the SDK scrolling content.
        grid = named(tree, "GRD_Content")
        children = kid(grid, "Children")[3]
        children[:] = [
            element for element in children
            if not find([element], lambda node: node[1] == "Name" and text(node) == "GameplayPlaceholder")
        ]
        menu_chrome(tree)
        background = named(tree, "RECT_Background")
        canvas = gameplay_canvas()
        # Draw the live textures first. An opaque menu plane above them
        # also blocks unpainted glyphs while page and mode events cross.
        cover = ui.rect("MenuCover", BLACK, binding=ui.bind_if("Visible", ui.PAGE(), PLAY_PAGE, "NOT_EQUAL"))
        for header in ("RECT_Header", "TXT_Header"):
            named(tree, header)[3].insert(2, ui.bind_if("Visible", ui.PAGE(), PLAY_PAGE, "NOT_EQUAL"))
        backdrops = [canvas, cover, menu_background(compact=WALLPAPER)]
        if WALLPAPER:
            # Modes 0..7 show the native style until the host acknowledges the
            # matching upload. Modes 8..15 show only the full-screen texture.
            ready = {i + len(STYLES): 100 for i in range(len(STYLES))}
            image = mode_image("MenuWallpaperHD", sky, ui.FILL(), ready)
            # compat17 predates ui.image(fill=True).
            kid(image, "SpecializedLayoutParams")[3].append(ui.V("Stretch", "FILL"))
            backdrops.append(image)
        for layer in backdrops:
            layer[3].insert(2, copy.deepcopy(kid(background, "DependencyLayoutParams")))
        index = children.index(background) + 1
        children[index:index] = backdrops
        if WALLPAPER:
            # Classic shares slot 0 with its icon. Only HDW can paint an
            # independent menu image, after the host confirms the upload.
            children.append(launch_layer(background, sky, ui.INT(2), SPLASH))
        return top, tree


app = DigammaLayout(
    name="Digamma", slug="digamma", glyph=DISPLAY_TEXTURE, version="0.4.13",
    header_color=INK, description="Game Boy, GBA, NES, SNES and Genesis games on the iFruit phone",
    changes="Matching menu icons, an independent icon picker and themed splash screens",
    parents={PLAY_PAGE: ui.UP, SETTINGS_PAGE: 0, LIBRARY_PAGE: 0},
)

# The live frame shares the launcher icon on this host.
app.icon_src = PHONE_ICON
app.icon_texture = display = app.picture(PHONE_ICON, 256, 0.5, tex=DISPLAY_TEXTURE, slot="display")
if HD:
    skin_tiles = [app.picture(art, 128, tex=tex, slot=f"shell{i}")
                  for i, (art, tex) in enumerate(zip(skin_pieces("pocket-black"), HD_TEXTURES))]
    if WALLPAPER:
        from ps5_wallpaper import wallpaper
        sky = app.picture(wallpaper(0), 128, tex="vehicle_underglow", slot="wallpaper")
else:
    skin_tiles = [
        tuple(app.picture(art, 128, tex=tex, slot=f"skin_{theme.replace('-', '_')}_{half}")
              for half, (art, tex) in enumerate(zip(compat_skin_pieces(theme), names)))
        for theme, names in SKIN_TEXTURES.items()
    ]


def heading(name, title):
    return ui.panel(name + "Bar", [
        ui.rect(name + "Tint", BLACK, radius=20, alpha=70),
        line(name, title, size=43, width=WIDTH - 54, height=76),
    ], ui.LP(WIDTH, 84, ha="HALIGN_CENTER"))


def system_tile(index):
    return page_tile(f"System{index}", LIBRARY_PAGE, 375, 120, [
        ui.label("SystemName", SYSTEMS[index], lp=ui.LP(262, 63, ha="HALIGN_LEFT",
                 va="VALIGN_CENTER", m=(84, 0, 0, 0)), color=INK,
                 size=35, halign="LEFT", fit=True),
    ], focus_event=f"DIGAMMA_SYS{index}")


def choice_label(name, label, states):
    # Static labels share one int so the six text slots can hold longer
    # values, custom filenames and any warning from the app.
    return ui.label(name, label, lp=ui.CENTER(WIDTH - 148, 64), color=INK,
                    size=35, halign="CENTER", fit=True,
                    binding=ui.bind_alpha(ui.INT(1), {i: 100 for i in states}, default=0))


def setting(event, slot=None):
    event = "DIGAMMA_" + event
    content = [
        line("SettingPrev", "‹", size=44, width=WIDTH - 72, color=INK),
        line("SettingNext", "›", size=44, width=WIDTH - 72, color=INK, align="RIGHT"),
    ]
    height = 116 if slot == 0 else 94
    if event == "DIGAMMA_STYLE":
        for i, style in enumerate(STYLES):
            content.append(ui.label(f"StyleName{i}", f"Menu style · {style}", lp=ui.CENTER(WIDTH - 148, 64),
                                    color=INK, size=35, halign="CENTER", fit=True,
                                    binding=ui.bind_alpha(ui.INT(0), {i: 100, i + len(STYLES): 100}, default=0)))
    elif event == "DIGAMMA_ICON":
        content.extend(compat_icon_picker())
        height = 150
    elif event == "DIGAMMA_SPEED":
        for i, speed in enumerate((2, 4, 8, 1.5, 3)):
            states = [n for n in range(len(ICON_NAMES)*10) if n % 10 // 2 == i]
            content.append(choice_label(f"{event}_{i}", f"Fast-forward · {speed}x", states))
    elif event == "DIGAMMA_AUDIO":
        # One muted badge uses the last available binding on this value.
        content.append(line("SoundTitle", "Sound · TV", size=35, align="CENTER"))
        content.append(ui.label("SoundMuted", "Muted", lp=ui.LP(176, 64, ha="HALIGN_RIGHT",
                                va="VALIGN_CENTER", m=(0, 0, 74, 0)), size=30, color="COLOR_VALUE_WARNING",
                                halign="CENTER", binding=ui.bind_alpha(ui.INT(1),
                                {i: 100 for i in range(1, len(ICON_NAMES)*10, 2)}, default=0)))
    else:
        if slot == 0:
            content.append(ui.label("SkinHeading", "Game skin", lp=ui.LP(WIDTH - 148, 40,
                                    ha="HALIGN_CENTER", m=(0, 7, 0, 0)), size=27, color=MUTED, halign="CENTER"))
        content.append(ui.label("SettingValue", " ", lp=ui.LP(WIDTH - 148, 62, ha="HALIGN_CENTER",
                                va="VALIGN_CENTER", m=(0, 35 if slot == 0 else 0, 0, 0)), color=INK,
                                size=35, halign="CENTER", fit=True, binding=ui.bind_text(ui.TEXT(slot))))
    if slot is not None:
        content = surface("Setting", content, ui.INT(0), packed=True)
    else:
        # A second light copy of these dynamic labels would exceed 32 bindings.
        content.insert(0, ui.rect("StyleSurface", "COLOR_BACKGROUND_XDARK", radius=14, alpha=88))
    button = menu_button(event, WIDTH, height, content)
    kid(kid(button, "BehaviorSet"), "Behaviors")[3].append(ui.adjustable(event))
    button[3].insert(button[3].index(kid(button, "Name")),
                     ui.bind_if("BehaviorSet.Behaviors.adjust.Enabled", ui.FPAGE(), SETTINGS_PAGE))
    # Each row needs its own vertical group. Left and Right adjust the value.
    return ui.stack("Nav_" + event, [button], ui.LP(ha="HALIGN_CENTER"),
                    padding=0, behaviors=[ui.nav(None)])


def resume_tile():
    tile = page_tile("ResumeGame", PLAY_PAGE, WIDTH, 80, [
        ui.label("ResumeTitle", "Quick Resume", lp=ui.CENTER(WIDTH - 60, 64), color=BLACK, size=34,
                 ellipsis=True, binding=ui.bind_text(ui.TEXT(0)))
    ], primary=True, highlighted=False)
    return show_when(row("ResumeRow", tile), ui.INT(1), 1)


def notice(name, top=0):
    card = ui.panel(name, [
        ui.rect("NoticeBack", BLACK, radius=18, alpha=86),
        line(f"{name}Text", size=31, width=706, slot=5, height=88, wrap=True),
    ], ui.LP(WIDTH, 92, ha="HALIGN_CENTER", m=(0, top, 0, 0)))
    if name == "GameplayMessage":
        return show_when(card, ui.INT(0), 1)
    return show_when(card, ui.INT(0), len(STYLES), "GREATER_EQUAL")


@app.screen
def library_home():
    settings = page_tile("OpenSettings", SETTINGS_PAGE, 498, 80, [
        ui.label("SettingsTitle", "Settings", lp=ui.CENTER(), color=INK, size=35),
    ])
    return ui.stack("LibraryHome", [
        heading("LibraryHeading", "Cartridge library"), resume_tile(), notice("LibraryNotice"),
        *(row(f"Systems{index // 2}", system_tile(index), system_tile(index + 1))
          for index in range(0, len(SYSTEMS), 2)),
        row("LibraryActions", settings, ui.button("DIGAMMA_REFRESH", "Refresh", 252, 80, size=30, radius=18)),
    ], ui.LP(), padding=14)


@app.page(SETTINGS_PAGE)
def settings_page():
    return ui.stack("SettingsPage", [
        heading("SettingsHeading", "Settings"), notice("SettingsNotice"),
        setting("STYLE"),
        setting("ICON"),
        setting("THEME", 0),
        setting("SCALING", 1),
        setting("OUTPUT", 2),
        setting("BUTTONS", 3),
        setting("SPEED"),
        setting("VOLUME", 4),
        setting("AUDIO"),
        ui.panel("SettingsGuide", [
            ui.rect("GuideTint", BLACK, radius=18, alpha=72),
            line("SettingsHelp", "Left / right   Change value     Circle   Back", size=29,
                 height=48, align="CENTER"),
        ], ui.LP(WIDTH, 72)),
    ], ui.LP(), padding=8)


def cartridge(index):
    labels = [line("CartridgeName", size=37, width=WIDTH - 70, slot=index, align="LEFT")]
    # The acknowledgement bit changes the background source, not the card colors.
    face = surface("Cartridge", labels, ui.INT(2), packed=WALLPAPER)
    # Compat17 owns navigation. Focus records the row and Cross follows
    # the native Play link, just as the system tiles open the browser.
    event = f"DIGAMMA_CART{index}"
    item = ui.panel(f"BTN_{event}", [
        ui.rect("RECT_Focus", style="WIDGET_FOCUS_ADORNMENT", radius=20, binding=ui.focus_binding()),
        ui.panel("CartridgeBody", face, ui.FILL(m=(8, 8, 8, 8))),
    ], ui.CENTER(WIDTH, 93), page_behaviors(PLAY_PAGE, event))
    return show_when(row(f"CartridgeRow{index}", item), ui.INT(0), index + 1, "GREATER_EQUAL")


@app.page(LIBRARY_PAGE)
def system_library():
    return ui.stack("SystemLibrary", [
        ui.panel("SystemHeading", [ui.rect("HeadingTint", BLACK, radius=18, alpha=70)] + [
            ui.label(f"SystemTitle{i}", title, lp=ui.CENTER(WIDTH - 54, 76), size=43, color=INK, halign="LEFT",
                     binding=ui.bind_alpha(ui.INT(1), {i: 100}, default=0))
            for i, title in enumerate(SYSTEMS)
        ], ui.LP(WIDTH, 76)),
        ui.panel("Range", [ui.rect("RangeTint", BLACK, radius=18, alpha=72),
            line("CartridgeRange", size=30, slot=5, width=706, height=82, wrap=True)], ui.LP(WIDTH, 86)),
        row("LibraryPaging",
            ui.button("DIGAMMA_PREV", "Previous", 244, 72, size=28, radius=18),
            ui.button("DIGAMMA_NEXT", "Next", 244, 72, size=28, radius=18),
            ui.button("DIGAMMA_REFRESH", "Refresh", 244, 72, size=28, radius=18)),
        *(cartridge(index) for index in range(ROW_COUNT)),
    ], ui.LP(), padding=13)


@app.page(PLAY_PAGE)
def play():
    return ui.panel("GameplayPlaceholder", [], ui.FILL())


if __name__ == "__main__":
    destination = args.out or ("build/ps5/compat_hd_wallpaper" if WALLPAPER else "build")
    app.build(os.path.abspath(destination))
