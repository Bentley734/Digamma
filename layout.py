"""Digamma's native FruitBasket screens."""

import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(os.environ["FRUITBASKET"]) / "sdk/layout"))
from phonekit import App
from phonekit import ui
from theme_art import THEME_WIDTH, THEME_HEIGHT, THEME_TOP, build_themes, default_icon

WIDTH = 768
INK = "COLOR_PURE_WHITE"
MUTED = "COLOR_TEXT_LIGHT_EMPHASIS_MEDIUM"
SURFACE = "COLOR_GRAY_XDARK"
ACCENT = "COLOR_VALUE_POSITIVE"
PLAY = 1
FIRST_SECTION = 2
SYSTEM_NAMES = ("Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "Super Nintendo", "Sega Genesis")
ROWS = 5
ICON = Path(__file__).with_name("icon.webp")
DISPLAY_TEXTURE = "audio_mix_haitian"
THEME_NAMES = ("Pocket Black", "Atomic Purple", "Plain")
MODE_STRIDE = len(THEME_NAMES) * 2
THEMED_PLAY = {i + mode * MODE_STRIDE: 100 for i in (1, 3) for mode in range(2)}
PLAIN_PLAY = {5: 100, 5 + MODE_STRIDE: 100}


def display_layer():
    # Both views share the same picture and stay in the non-scrolling part of the phone.
    return [ui.panel("PAN_GameVideo", [
        ui.image("IMG_PlainVideo", display, ui.LP(720, 648, ha="HALIGN_CENTER", m=(0, 99, 0, 0)),
                 binding=ui.bind_alpha(ui.INT(2), PLAIN_PLAY, default=0)),
        ui.image("IMG_ThemedVideo", display,
                 ui.LP(THEME_WIDTH, THEME_HEIGHT, ha="HALIGN_CENTER", m=(0, THEME_TOP, 0, 0)),
                 binding=ui.bind_alpha(ui.INT(2), THEMED_PLAY, default=0)),
    ], ui.FILL(), binding=ui.bind_alpha(ui.PAGE(), {PLAY: 100}, default=0))]


app = App(
    name="Digamma", slug="digamma", glyph=DISPLAY_TEXTURE,
    header_color=ACCENT, version="0.2.5-preview",
    description=os.environ.get("DIGAMMA_DESCRIPTION", "Retro cartridges on your phone"),
    changes="Separate cartridge lists for all six systems",
    parents={PLAY: FIRST_SECTION}, footer_items=display_layer, footer_height=1,
)
# The single 256px picture is the home icon until a game frame is displayed.
app.icon_src = ICON if ICON.is_file() else default_icon()
app.icon_texture = display = app.picture(app.icon_src, 256, 0.5, tex=DISPLAY_TEXTURE, slot="display")


def row(name, *items, gap=12):
    return ui.stack(name, list(items), ui.LP(ha="HALIGN_CENTER"),
                    horizontal=True, padding=gap, behaviors=[ui.row_nav()])


def line(name, title, size, *, slot=None, color=INK, width=WIDTH, height=66, align="LEFT", wrap=False):
    binding = None if slot is None else ui.bind_text(ui.TEXT(slot))
    return ui.label(name, title, "WIDGET_SUBHEADER_TEXT", ui.LP(width, height, ha="HALIGN_CENTER"),
                    color=color, size=size, binding=binding, halign=align, wrap=wrap, ellipsis=not wrap)


def cart_row(index):
    action = ui.panel(
        f"BTN_Cartridge{index}",
        [ui.rect("RECT_CartBg", SURFACE, radius=22),
         ui.rect("RECT_CartFocus", style="WIDGET_FOCUS_ADORNMENT", radius=22, binding=ui.focus_binding()),
         ui.label("TXT_Cartridge", " ", "WIDGET_SUBHEADER_TEXT", ui.LP(WIDTH - 72, 60, m=(24, 16, 0, 0)),
                  color=INK, size=39, ellipsis=True, halign="LEFT", binding=ui.bind_text(ui.TEXT(index)))],
        ui.LP(WIDTH, 94), [ui.focusable(), ui.selectable(ui.event(f"DIGAMMA_CART{index}"))],
    )
    return ui.stack(
        f"STACK_Cartridge{index}", [action], ui.LP(ha="HALIGN_CENTER"), horizontal=True,
        behaviors=[ui.row_nav()], binding=ui.bind_if("Visible", ui.INT(0), index + 1, op="GREATER_EQUAL"),
    )


def play_link():
    return ui.panel(
        "BTN_Play",
        [ui.rect("RECT_PlayBg", ACCENT, radius=25),
         ui.rect("RECT_PlayFocus", style="WIDGET_FOCUS_ADORNMENT", radius=25, binding=ui.focus_binding()),
         ui.label("TXT_Play", "Play selected cartridge", "WIDGET_SUBHEADER_TEXT", ui.CENTER(),
                  color="COLOR_PURE_BLACK", size=35)],
        ui.LP(530, 86), ui.page_link(PLAY),
    )


def video_option(event, label, width, choices):
    labels = [ui.label(f"TXT_{event}{i}", f"{label} · {name}", "WIDGET_SUBHEADER_TEXT", ui.CENTER(),
                       color=INK, size=30,
                       binding=ui.bind_alpha(ui.INT(2), {v: 100 for v in states}, default=0))
              for i, (name, states) in enumerate(choices)]
    return ui.button(event, label, width, 72, content=ui.panel(f"PAN_{event}Label", labels, ui.FILL()))


def video_options():
    themes = [(name, (i * 2, i * 2 + 1, i * 2 + MODE_STRIDE, i * 2 + MODE_STRIDE + 1))
              for i, name in enumerate(THEME_NAMES)]
    outputs = [(name, range(i * MODE_STRIDE, (i + 1) * MODE_STRIDE))
               for i, name in enumerate(("30 FPS", "Native"))]
    return row("STACK_VideoOptions", video_option("DIGAMMA_THEME", "Theme", 470, themes),
               video_option("DIGAMMA_OUTPUT", "Video", 270, outputs))


@app.screen
def systems():
    return ui.stack("STACK_Systems", [
        line("TXT_Systems", "Systems", 56, height=78),
        *[system_row(i, name) for i, name in enumerate(SYSTEM_NAMES)],
        ui.stack("STACK_SystemsStatus", [line("TXT_SystemsStatus", " ", 32, slot=5, color=MUTED,
              height=60, wrap=True)], ui.LP(), binding=ui.bind_if("Visible", ui.INT(0), 1)),
        row("STACK_RefreshSystems", ui.button("DIGAMMA_REFRESH", "Refresh", 240, 72, size=34)),
        video_options(),
    ], ui.LP(), padding=14)


def system_row(index, name):
    # Text 5 also carries any library error. Suppress the last count while it does.
    count_binding = ui.bind_text(ui.TEXT(index))
    if index == len(SYSTEM_NAMES) - 1:
        count_binding = ui.merge(count_binding, ui.bind_alpha(ui.INT(0), {0: 100}, default=0))
    button = ui.panel(f"BTN_System{index}", [
        ui.rect("RECT_SystemBg", SURFACE, radius=24),
        ui.rect("RECT_SystemFocus", style="WIDGET_FOCUS_ADORNMENT", radius=24, binding=ui.focus_binding()),
        ui.label("TXT_System", name, "WIDGET_SUBHEADER_TEXT", ui.LP(530, 57, m=(27, 16, 0, 0)),
                 color=INK, size=40, halign="LEFT", fit=True),
        ui.label("TXT_SystemCount", " ", "WIDGET_SUBHEADER_TEXT",
                 ui.LP(116, 57, ha="HALIGN_RIGHT", m=(0, 16, 49, 0)),
                 color=MUTED, size=34, halign="RIGHT", binding=count_binding),
        ui.label("TXT_SystemArrow", ">", "WIDGET_SUBHEADER_TEXT",
                 ui.LP(22, 57, ha="HALIGN_RIGHT", m=(0, 16, 20, 0)), color=ACCENT, size=31),
    ], ui.LP(WIDTH, 86), ui.page_link(FIRST_SECTION + index))
    return row(f"STACK_System{index}", button)


def library():
    titles = [ui.label(f"TXT_Library{i}", name, "WIDGET_SUBHEADER_TEXT", ui.LP(WIDTH, 78),
                       color=INK, size=53,
                       binding=ui.bind_alpha(ui.INT(2), {i: 100}, default=0))
              for i, name in enumerate(SYSTEM_NAMES)]
    return ui.stack("STACK_Library", [
        ui.panel("PAN_LibraryTitle", titles, ui.LP(WIDTH, 78)),
        line("TXT_LibraryStatus", " ", 34, slot=5, color=MUTED, height=100, wrap=True),
        row("STACK_Paging", ui.button("DIGAMMA_PREV", "Previous", 200, 76, size=34),
            ui.button("DIGAMMA_NEXT", "Next", 200, 76, size=34), ui.button("DIGAMMA_REFRESH", "Refresh", 200, 76, size=34)),
        *(cart_row(i) for i in range(ROWS)),
        ui.stack("STACK_Play", [play_link()], ui.LP(ha="HALIGN_CENTER"), horizontal=True,
                 behaviors=[ui.row_nav()], binding=ui.bind_if("Visible", ui.INT(1), 1)),
    ], ui.LP(), padding=15)


for section_page in range(FIRST_SECTION, FIRST_SECTION + len(SYSTEM_NAMES)):
    app.page(section_page)(library)


@app.page(PLAY)
def player():
    screen = ui.panel(
        "PAN_Display",
        [ui.rect("RECT_DisplayBezel", SURFACE, radius=20)],
        ui.LP(WIDTH, 688, ha="HALIGN_CENTER"),
    )
    controls = ui.stack("STACK_PlainPlayer", [
        line("TXT_ActiveCartridge", " ", 36, slot=0),
        screen,
        line("TXT_MainControls", " ", 30, slot=3, height=76, align="CENTER", wrap=True),
        line("TXT_ExtraControls", " ", 30, slot=4, height=76, align="CENTER", wrap=True),
        line("TXT_PlayerStatus", " ", 34, color=MUTED, slot=5, height=110, wrap=True),
    ], ui.LP(), padding=13, binding=ui.bind_alpha(ui.INT(2), dict.fromkeys(THEMED_PLAY, 0), default=100))
    heading = ui.stack("STACK_ThemedPlayer", [
        line("TXT_ThemedCartridge", " ", 31, slot=0, width=THEME_WIDTH, height=36, align="CENTER"),
        line("TXT_ThemedStatus", " ", 27, slot=5, color=MUTED, width=THEME_WIDTH, height=36, align="CENTER"),
    ], ui.LP(), padding=0, binding=ui.bind_alpha(ui.INT(2), THEMED_PLAY, default=0))
    return ui.panel("PAN_Player", [controls, heading], ui.LP())


if __name__ == "__main__":
    app.main()
    build_themes(Path(sys.argv[1] if len(sys.argv) > 1 else "build"))
