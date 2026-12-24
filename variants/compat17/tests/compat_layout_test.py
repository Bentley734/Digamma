"""Build and inspect all three compat17 layouts, including boot and page transitions."""

import argparse
import json
import operator
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

if __package__:
    from .layout_test import check_launch_layer, check_library_focus, check_light_surface, check_picker, check_skin_grid
else:
    from layout_test import check_launch_layer, check_library_focus, check_light_surface, check_picker, check_skin_grid


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fruitbasket", type=Path, default=ROOT / "vendor/fruitbasket_compat17",
                        help="Use a full compat17 checkout to check host.c as well")
    sdk = parser.parse_args().fruitbasket.resolve()
    sys.path.insert(0, str(ROOT))
    sys.path.insert(0, str(sdk / "sdk/layout"))
    from phonekit import picture, ui
    from phonekit.app import _binding_limit, _unique_focusables
    from phonekit.game import find, kid, kids, named, text
    from phonekit.rbftree import parse
    from ps5_wallpaper import wallpaper as make_wallpaper

    def attribute(node, name, default=None):
        for item in node[3]:
            if item[0] != "A" or item[1] != name:
                continue
            kind, data = item[2:]
            if kind == 0x10:
                return struct.unpack("<q", data)[0]
            if kind == 0x40:
                return struct.unpack("<d", data)[0]
            if kind == 0x60:
                return data[2:].decode("ascii")
            return kind == 0x20
        return default

    def values(node, prop):
        return [text(item) for item in find([node], lambda item: item[1] == prop)]

    def caption(parent, name, slot):
        assert values(named([parent], name), "Path") == ["RawText", ui.TEXT(slot)], name

    def geometry(node):
        params = kid(node, "LayoutParams")
        return tuple(attribute(params, key, 0) for key in ("leftMargin", "topMargin", "width", "height"))

    def texture(node):
        return text(kid(node, "TiledTextureId"))

    def visible(node, state):
        name = text(kid(node, "Name"))
        shown = attribute(node, "Visible", True)
        alpha = attribute(node, "Alpha", 100)
        for bindings in kids(node, "BindingSet"):
            for link in kids(kid(bindings, "LinkRequests"), "Item"):
                prop = text(kid(kid(link, "MemberPath"), "Path"))
                path = text(kid(kid(link, "BindingSetup"), "Path"))
                if path not in state:
                    continue
                convert = kids(link, "Converter")
                if not convert:
                    continue
                value = state[path]
                if prop == "Visible":
                    names = kids(convert[0], "Operator")
                    comparison = text(names[0]) if names else None
                    compare = {None: operator.eq, "GREATER_EQUAL": operator.ge,
                               "LESS_EQUAL": operator.le, "NOT_EQUAL": operator.ne}[comparison]
                    shown = compare(value, attribute(kid(convert[0], "TargetValue"), "value"))
                elif prop == "Alpha":
                    mapping = {
                        int(attribute(item, "key")): attribute(item, "value")
                        for item in kids(kid(convert[0], "Dictionary"), "Item")
                    }
                    alpha = mapping.get(value, attribute(convert[0], "Default"))
        if not shown or not alpha:
            return set()
        return {name}.union(*(visible(child, state) for scope in kids(node, "Children")
                             for child in kids(scope, "Item")))

    def check(target, hd, dedicated=False):
        args = ["--hd"] if hd else []
        if dedicated:
            args.append("--wallpaper")
        subprocess.run([sys.executable, ROOT / "compat_layout.py", target, *args], check=True,
                       env={**os.environ, "FRUITBASKET": str(sdk)})
        _, tree = parse((target / "rbf/screen.rbf").read_bytes())
        _unique_focusables(tree, 0)
        counts = _binding_limit(tree)
        assert max(counts.values()) <= 32
        # The v0.4.8 HD screen had 1,099 widgets. Prevent large native
        # wallpaper subtrees from pushing gameplay behind hundreds of nodes.
        widgets = find(tree, lambda n: n[1] == "Item" and kids(n, "LayoutParams"))
        assert len(widgets) <= (500 if dedicated else 625), len(widgets)
        manifest = json.loads((target / "app.json").read_text(encoding="utf-8"))
        assert manifest["slug"] == "digamma" and manifest["version"] == "0.4.13"
        assert (target / "rbf/screen.rbf").stat().st_size <= 512 * 1024
        header = (target / "app_gen.h").read_text(encoding="utf-8")
        assert "#define APP_SINGLE 1" in header and "#define PIC_DISPLAY 0 " in header
        options = ["STYLE", "ICON", "THEME", "SCALING", "OUTPUT", "BUTTONS", "SPEED", "VOLUME", "AUDIO"]
        assert re.findall(r"EV_DIGAMMA_(\w+)", header) == [
            *(f"SYS{i}" for i in range(6)), "REFRESH", "PREV", "NEXT",
            *(f"CART{i}" for i in range(5)), *options]
        pictures = (target / "pictures.h").read_text(encoding="ascii")
        # Check the packed icon itself, including compat17's shared live slot.
        source_icon = str(ROOT / "assets/pc-icons/iphone.png")
        # Match FruitBasket's visible diameter, even if a source has transparent margins.
        listing = picture.load_rgba(source_icon, 128, 128, 0.22)
        tile = picture.load_rgba(source_icon, 256, 256, 0.5)
        for image in (listing, tile):
            mid = len(image) // 2
            assert image[mid, :, 3].min() >= 128 and image[:, mid, 3].min() >= 128
        assert (target / "icon.bc7").read_bytes() == picture.bc7(listing)
        launcher = picture.bc7(tile)
        pixels = re.search(r"PIC0\[65536\] = \{([\d,]+)\};", pictures)
        assert pixels and bytes(map(int, pixels[1].split(","))) == launcher
        table = next(line for line in pictures.splitlines() if "APP_PICS[" in line)
        count = 11 if dedicated else (10 if hd else 5)
        assert f"APP_PICS[{count}]" in table and f"#define APP_NPICS {count}\n" in pictures
        assert ("#define PIC_WALLPAPER 10 " in header) == dedicated
        assert ("0x9a0d8118de0ecb57ull" in table) == dedicated

        def widget(name):
            return named(tree, name)

        # These are the exact BC7 keys and order accepted by compat_icon() in host.c.
        keys = (0x10a999ef905e45be, 0x0eb2444b75ad2aaf, 0xc06674dea9cc7c2a,
                0x309204106ebbe89c, 0xe78eb4df0991acaf, 0x63309a7ba302d55c, 0x5f26c8b4736d092b,
                0x346903df0d1b4ecd, 0x0beea6eb1281e00d, 0xb1575e46d9b76387)
        host = sdk / "sdk/runtime/host.c"
        if host.is_file():
            source = host.read_text(encoding="utf-8")
            frame = re.search(r"#define\s+DIGAMMA_FRAME_KEY\s+UINT64_C\((0x\w+)\)", source)
            skins = re.search(r"digamma_skin_keys\[\]\s*=\s*\{([^}]+)\}", source)
            assert frame and skins
            assert int(frame[1], 16) == keys[0]
            host_keys = tuple(int(k, 16) for k in re.findall(r"UINT64_C\((0x\w+)\)", skins[1]))
            extra = re.search(r"digamma_hd_extra\[\]\s*=\s*\{([^}]+)\}", source)
            if extra:
                host_keys += tuple(int(k, 16) for k in re.findall(r"UINT64_C\((0x\w+)\)", extra[1]))
                assert host_keys == keys[1:]
            else:
                assert host_keys in (keys[1:5], keys[1:])
        tile_names = [f"Shell0_{i}" for i in range(9)] if hd else ["Shell0_0", "Shell0_1", "Shell1_0", "Shell1_1"]
        decks = [check_skin_grid(widget, geometry, "Shell0_", legacy=not hd),
                 check_skin_grid(widget, geometry, "Shell1_", sp=hd, legacy=not hd), set()]
        for index, name in enumerate(("FitPlain", *tile_names)):
            key = picture.key(texture(widget(name)))
            side = 256 if index == 0 else 128
            assert key == keys[index]
            assert f"0x{key:016x}ull, {side}, {side}, 0x62, {side**2}, PIC{index}" in table
            if index and hd:
                i = index - 1
                assert f"#define PIC_SHELL{i} {index} " in header
                assert not values(kid(widget(name), "SpecializedLayoutParams"), "Stretch")
                if i < 8:
                    sp = widget(f"Shell1_{i}")
                    assert texture(sp) == texture(widget(name))
                    assert not values(kid(sp, "SpecializedLayoutParams"), "Stretch")
            elif index:
                theme, half = divmod(index - 1, 2)
                skin = ("POCKET_BLACK", "ATOMIC_PURPLE")[theme]
                assert f"#define PIC_SKIN_{skin}_{half} {index} " in header
                tile = widget(name)
                assert values(kid(tile, "SpecializedLayoutParams"), "Stretch") == ["FILL"]

        grid, canvas = widget("GRD_Content"), widget("GameplayCanvas")
        wallpaper = widget("MenuWallpaper")
        content = kids(kid(grid, "Children"), "Item")
        cover = widget("MenuCover")
        start = content.index(widget("RECT_Background")) + 1
        assert content[start:start + 3] == [canvas, cover, wallpaper]
        assert content.index(widget("RECT_Header")) > content.index(wallpaper) + int(dedicated)
        assert content.index(widget("TXT_Header")) > content.index(wallpaper) + int(dedicated)
        assert kid(cover, "LayoutParams") == ui.FILL()
        assert attribute(kid(cover, "DependencyLayoutParams"), "rowSpan") == 2
        assert text(kid(cover, "Color")) == "COLOR_PURE_BLACK" and attribute(cover, "Alpha", 100) == 100
        assert visible(cover, {}) == {"MenuCover"}
        assert attribute(kid(wallpaper, "DependencyLayoutParams"), "rowSpan") == 2
        assert not values(wallpaper, "TiledTextureId")
        if dedicated:
            image = widget("MenuWallpaperHD")
            splash = widget("LaunchSplash")
            assert content[-1] is splash and texture(splash) == texture(image)
            check_launch_layer(splash, image, ui.INT(2), 16, attribute, values, visible)
            for name in ("ResumeGame", "System0"):
                select = kid(widget(name + "_P0"), "BindingSet")
                assert values(select, "Path") == ["BehaviorSet.Behaviors.selectable.Enabled", ui.INT(0)]
                assert values(select, "Operator") == ["NOT_EQUAL"]
                link = kid(kid(select, "LinkRequests"), "Item")
                assert attribute(kid(kid(link, "Converter"), "TargetValue"), "value") == -1
            assert content[content.index(wallpaper) + 1] is image
            assert kid(image, "DependencyLayoutParams") == kid(wallpaper, "DependencyLayoutParams")
            assert kid(image, "LayoutParams") == ui.FILL()
            assert values(kid(image, "SpecializedLayoutParams"), "Stretch") == ["FILL"]
            assert texture(image) == "vehicle_underglow" and picture.key(texture(image)) == 0x9a0d8118de0ecb57
            assert table.endswith("{0x9a0d8118de0ecb57ull, 128, 128, 0x62, 16384, PIC10}};")
            pixels = re.search(r"PIC10\[16384\] = \{([\d,]+)\};", pictures)
            assert pixels and bytes(map(int, pixels[1].split(","))) == picture.bc7(
                picture.load_rgba(make_wallpaper(0), 128, 128))
            assert attribute(image, "Visible", True) and attribute(image, "Alpha") == 0
            assert values(image, "Path") == ["Alpha", ui.INT(2)]
            converter = kid(kid(kid(kid(image, "BindingSet"), "LinkRequests"), "Item"), "Converter")
            assert attribute(converter, "Default") == 0
            assert {int(attribute(item, "key")): attribute(item, "value")
                    for item in kids(kid(converter, "Dictionary"), "Item")} == {i: 100 for i in range(8, 16)}
            assert not visible(image, {})
        else:
            assert "MenuWallpaperHD" not in values(grid, "Name")
            assert "LaunchSplash" not in values(grid, "Name")
            assert "PIC_WALLPAPER" not in header
        assert attribute(kid(canvas, "DependencyLayoutParams"), "rowSpan") == 2
        # The canvas itself must contain no opaque content or global Alpha.
        assert attribute(canvas, "Visible", True) and not kids(canvas, "BindingSet")
        assert attribute(canvas, "Alpha") is None
        assert [text(kid(c, "Name")) for c in kids(kid(canvas, "Children"), "Item")] == [
            "BackdropPage", "GameplayTextures", "HudPage"]
        for prefix in ("Backdrop", "Hud"):
            for suffix in ("Page", "Active"):
                assert attribute(widget(prefix + suffix), "Visible") is False
        textures = widget("GameplayTextures")
        assert attribute(textures, "Visible", True) and attribute(textures, "Alpha") == 0
        for layer in kids(kid(textures, "Children"), "Item"):
            if text(kid(layer, "Name")) == "WaitingForSkin":
                assert hd and attribute(layer, "Alpha", 100) == 100
                continue
            assert attribute(layer, "Alpha") == 0 and attribute(layer, "Visible", True)
            deck = text(kid(layer, "Name")).startswith("DeckShell")
            assert values(layer, "Path") == ["Alpha", ui.INT(2)] + (["Visible", ui.INT(1)] if hd and deck else [])
            if deck:
                if hd:
                    assert geometry(layer) == (0, 0, 864, 1536)
                for tile in kids(kid(layer, "Children"), "Item"):
                    assert texture(tile) and attribute(tile, "Visible", True)
            else:
                assert texture(layer)
        assert visible(canvas, {}) == {"GameplayCanvas"}
        assert not values(canvas, "HashParameter") and "focusable" not in values(canvas, "Name")
        assert values(widget("back1"), "HashParameter") == ["PAGE_UP"]
        assert all(values(widget(f"back{i}"), "HashParameter") == ["PAGE_0"] for i in (2, 3))

        home, library, settings = (widget(f"SV_Options_P{i}") for i in (0, 2, 3))
        systems = ("Game Boy", "Game Boy Color", "Game Boy Advance", "NES", "Super Nintendo", "Sega Genesis")
        styles = ("iPhone", "iPhone Dark", "Liquid Glass", "Liquid Glass Dark",
                  "Golden Hour", "Vice Pink", "Golden Hour Dark", "Vice Pink Dark")
        backgrounds = {f"Style{i}" for i in range(8)}
        assert visible(wallpaper, {}) & backgrounds == {"Style0"}
        style_button = widget("BTN_DIGAMMA_STYLE_P3")
        for i, title in enumerate(styles):
            # The SDK reads UTF-8 label bytes as Latin-1 strings.
            label = named([style_button], f"StyleName{i}")
            assert text(kid(label, "RawText")).encode("latin1").decode() == f"Menu style · {title}"
            for page in (0, 2, 3):
                state = {ui.PAGE(): page, ui.INT(2): i}
                shown = visible(wallpaper, state)
                assert shown & backgrounds == {f"Style{i}"}
                assert ("CoastPalms" in shown) == (i >= 4 and not dedicated)
                if dedicated:
                    assert not visible(image, state)
                    state[ui.INT(2)] = i + 8
                    assert visible(image, state) == {"MenuWallpaperHD"}
                    assert visible(wallpaper, state) == {"MenuWallpaper"}
            for notice in (0, 1):
                # The caption and the alert share INT(0) on Home and Settings.
                state = {ui.INT(0): i + 8 * notice}
                assert ("LibraryNotice" in visible(home, {**state, ui.PAGE(): 0})) == bool(notice)
                shown = visible(settings, {**state, ui.PAGE(): 3})
                assert ("SettingsNotice" in shown) == bool(notice)
                assert {n for n in shown if n.startswith("StyleName")} == {f"StyleName{i}"}
        for page in range(4):
            # A page change and a mode update may arrive in either order.
            # Include all-zero app fields and a stale, acknowledged skin.
            for mode in (0, 16, 119, 120, 133, 169, 171, 193):
                flag = int(bool(mode))
                state = {ui.PAGE(): page, ui.INT(0): 8 * flag if page in (0, 3) else flag,
                         ui.INT(1): 2 if mode else 0, ui.INT(2): mode}
                shown = visible(grid, state)
                for item in ("MenuCover", "RECT_Header", "TXT_Header"):
                    assert (item in shown) == (page != 1), (item, page, mode)
                if mode >= 16:
                    assert visible(wallpaper, state) == {"MenuWallpaper"}
                    assert "MenuWallpaperHD" not in shown
                assert ("SV_Options_P0" in shown) == (page == 0)
                assert ("SV_Options_P2" in shown) == (page == 2)
                assert ("SV_Options_P3" in shown) == ("SettingsHeading" in shown) == (page == 3)
                assert ("GameplayBlack" in shown) == ("HudActive" in shown) == (page == 1 and mode >= 120)
                if page != 1:
                    assert visible(canvas, state) == {"GameplayCanvas"}
                    if page == 0:
                        assert {"LibraryHeading", "OpenSettings_P0", "System0_P0", "System5_P0"} <= shown
                    elif page == 2:
                        assert {"SystemHeading", "BTN_DIGAMMA_PREV_P2", "BTN_DIGAMMA_NEXT_P2"} <= shown
                    else:
                        assert ("SettingsNotice" in shown) == bool(mode)
                        assert all(f"BTN_DIGAMMA_{event}_P3" in shown for event in options)

        assert values(widget("LibraryActions_P0"), "HashParameter") == ["PAGE_3", "DIGAMMA_REFRESH"]
        assert values(widget("OpenSettings_P0"), "RawText") == ["Settings", "Settings"]
        check_light_surface(widget("OpenSettings_P0"), "LightTile", visible, ui.INT(0), packed=True)
        assert "adjust" not in values(home, "Name")
        caption(home, "ResumeTitle", 0)
        check_library_focus(widget, attribute, values, visible)
        caption(home, "LibraryNoticeText", 5)
        caption(settings, "SettingsNoticeText", 5)
        for i, title in enumerate(systems):
            tile = widget(f"System{i}_P0")
            assert values(tile, "HashParameter") == [f"DIGAMMA_SYS{i}", "PAGE_2"]
            assert values(tile, "RawText") == [title, title]
            assert values(widget(f"SystemTitle{i}"), "RawText") == [title]
            check_light_surface(tile, "LightTile", visible, ui.INT(0), packed=True)
            shown = visible(library, {ui.PAGE(): 2, ui.INT(1): i})
            assert {n for n in shown if n.startswith("SystemTitle")} == {f"SystemTitle{i}"}
            assert "StartGame_P2" not in shown

        rows = kids(kid(widget("SP_Options_P3"), "Children"), "Item")
        groups = [text(kid(row, "Name")) for row in rows if kids(row, "BehaviorSet")]
        assert groups == [f"Nav_DIGAMMA_{event}_P3" for event in options]
        assert "setFocus" in values(widget(groups[0]), "Name")
        slots = {"THEME": 0, "SCALING": 1, "OUTPUT": 2, "BUTTONS": 3, "VOLUME": 4}
        for key in options:
            event = "DIGAMMA_" + key
            button = widget(f"BTN_{event}_P3")
            if key in slots:
                caption(button, "SettingValue", slots[key])
                check_light_surface(button, "LightSetting", visible, ui.INT(0), packed=True)
            assert values(button, "HashParameter") == [event, event]
            # A focusable outside a navigable group can be skipped by the D-pad.
            group = widget(f"Nav_{event}_P3")
            assert kids(kid(group, "Children"), "Item") == [button]
            assert "navigable" in values(kid(group, "BehaviorSet"), "Name")
            assert not any("WRAPPING_X" in flag for flag in values(group, "Flags"))
            gate = kid(kid(kid(button, "BindingSet"), "LinkRequests"), "Item")
            assert values(gate, "Path") == ["BehaviorSet.Behaviors.adjust.Enabled", ui.FPAGE()]
            assert attribute(kid(kid(gate, "Converter"), "TargetValue"), "value") == 3
            assert "adjust" in values(button, "Name") and "selectable" in values(button, "Name")
        # The old hosts have only three integers. Every speed, mute and
        # icon combination must still select exactly the right chip and text.
        picker = widget("BTN_DIGAMMA_ICON_P3")
        for i in range(9):
            choice = named([picker], f"IconChoice{i}")
            x, y, w, h = geometry(named([choice], "IconRing"))
            assert (w, h) == (58, 58)
            assert geometry(named([picker], f"IconSwatch{i}")) == (x + 8, y + 8, 42, 42)
        for state in range(90):
            fields = {ui.PAGE(): 3, ui.INT(1): state, ui.INT(0): state % 16}
            shown = visible(settings, fields)
            check_picker(picker, state // 10, fields, visible, compat=True)
            assert {n for n in shown if n.startswith("DIGAMMA_SPEED_")} == {f"DIGAMMA_SPEED_{state % 10 // 2}"}
            assert "SoundTitle" in shown and ("SoundMuted" in shown) == bool(state % 2)
            assert ("SettingsNotice" in shown) == (state % 16 >= 8)
            assert all(f"BTN_DIGAMMA_{key}_P3" in shown for key in options)
        for flag in (0, 1):
            shown = visible(home, {ui.PAGE(): 0, ui.INT(0): 8 * flag, ui.INT(1): flag})
            assert ("ResumeGame_P0" in shown) == ("LibraryNotice" in shown) == bool(flag)
        caption(library, "CartridgeRange", 5)
        carts = [f"DIGAMMA_CART{i}" for i in range(5)]
        assert values(library, "HashParameter") == [
            "DIGAMMA_PREV", "DIGAMMA_NEXT", "DIGAMMA_REFRESH",
            *(action for event in carts for action in (event, "PAGE_1")),
        ]
        assert "Play selected cartridge" not in values(library, "RawText")
        for i, event in enumerate(carts):
            button = widget(f"BTN_{event}_P2")
            behaviors = kids(kid(kid(button, "BehaviorSet"), "Behaviors"), "Item")
            assert [attribute(b, "type") for b in behaviors] == [
                "uiScreenFocusableBehavior", "uiFocusedScriptEventBehavior", "uiScreenSelectableBehavior"]
            assert values(behaviors[1], "HashParameter") == [event]
            assert values(behaviors[2], "HashParameter") == ["PAGE_1"]
            caption(button, "CartridgeName", i)
            check_light_surface(button, "LightCartridge", visible, ui.INT(2), packed=dedicated)
        for count in range(6):
            shown = visible(library, {ui.PAGE(): 2, ui.INT(0): count})
            assert [ev for ev in carts if f"BTN_{ev}_P2" in shown] == carts[:count]

        # Each mode shows the live frame even while waiting for the host's
        # acknowledgement. Show the shell only after the host has painted it.
        def layers(mode):
            names = visible(canvas, {ui.PAGE(): 1, ui.INT(2): mode})
            return {name for name in names if name.startswith(("Integer", "Fit", "Shell", "UnderShell", "DeckShell"))}

        assert not layers(0) and not layers(120)
        waiting = visible(canvas, {ui.PAGE(): 1, ui.INT(0): 1, ui.INT(1): 0, ui.INT(2): 120})
        assert {"GameplayBlack", "GameplayMessage", "GameplayMessageText"} <= waiting
        for theme in range(3):
            sp = hd and theme == 1
            group, center, fit = ("Themed", 389, 826) if theme < 2 else ("Plain", 768, 856)
            if sp:
                group, center, fit = "SP", 328, 656
            for scale in ((1, 2, 3, 5) if sp else (2, 3, 4, 5)):
                mode = 121 + 2 * theme + 6 * scale
                frame = f"Fit{group}" if scale == 5 else f"Integer{group}{scale}"
                side = fit if scale == 5 else 256 * scale
                assert geometry(widget(frame)) == (0, center - side // 2, side, side)
                assert text(kid(kid(widget(frame), "LayoutParams"), "horizontalAlignment")) == "HALIGN_CENTER"
                assert not values(kid(widget(frame), "SpecializedLayoutParams"), "Stretch")
                assert picture.key(texture(widget(frame))) == keys[0]
                assert layers(mode) == {frame} and not layers(mode - 1)
                assert layers(mode + 36) == decks[theme] | {frame}
        # The real phone may draw children of a transparent panel. Both
        # cards must start hidden and require an exact Visible comparison.
        profiles = [("", 0, 137 if hd else 169)]
        if hd:
            profiles += [("Panel", 12, 169), ("SP", -3, 171)]
        for prefix, base, mode in profiles:
            for offset, name in enumerate(("ControllerOverlay", "GameTools"), 1):
                card = widget(prefix + name)
                assert attribute(card, "Visible") is False and attribute(card, "Alpha") is None
                link = kid(kid(kid(card, "BindingSet"), "LinkRequests"), "Item")
                assert values(link, "Path") == ["Visible", ui.INT(1)]
                converter = kid(link, "Converter")
                assert not kids(converter, "Operator")
                assert attribute(kid(converter, "TargetValue"), "value") == base + offset
            for overlay in (0, 1, 2):
                for notice in (0, 1):
                    state = {ui.PAGE(): 1, ui.INT(0): notice, ui.INT(1): base + overlay, ui.INT(2): mode}
                    shown = visible(canvas, state)
                    for part in ("ControllerOverlay", "HintBackdrop", "ControlRow1", "AudioShortcut",
                                 "GameTools", "ToolsBackdrop", "ToolName"):
                        expected = 2 if part in ("GameTools", "ToolsBackdrop", "ToolName") else 1
                        assert {n for n in shown if n.endswith(part)} == (
                            {prefix + part} if overlay == expected else set()), (state, part)
                    assert ("GameplayMessage" in shown) == bool(notice)
                    if hd:
                        assert ("WaitingForSkin" in shown) == (base == 0)
                        assert ("DeckShell0_" in shown) == (base == 12)
                        assert ("DeckShell1_" in shown) == (base == -3)
                        # Force a stale mode for the opposite shape. Neither
                        # geometry may be drawn across this transition.
                        if base:
                            state[ui.INT(2)] = 171 if base == 12 else 169
                            assert not (visible(canvas, state) & (decks[0] | decks[1]))
        for _, base, _ in profiles:
            for mode in (120, 127, 145, 151, 153, 189):
                shown = visible(canvas, {ui.PAGE(): 1, ui.INT(1): base, ui.INT(2): mode})
                assert not any(n.endswith(("ControllerOverlay", "HintBackdrop", "GameTools", "ToolsBackdrop"))
                               for n in shown)
        for name, slot in (("CartridgeTitle", 0), ("ControlRow1", 3), ("ControlRow2", 4), ("AudioShortcut", 2),
                           ("ToolsGame", 0), ("ToolValue", 1), ("ToolName", 2), ("ToolActions", 3),
                           ("ToolNavigation", 4), ("GameplayMessageText", 5)):
            caption(canvas, name, slot)
        return header.split("#define PIC_DISPLAY")[0]

    with tempfile.TemporaryDirectory() as output:
        invalid = subprocess.run([sys.executable, ROOT / "compat_layout.py", output, "--wallpaper"],
                                 env={**os.environ, "FRUITBASKET": str(sdk)}, capture_output=True, text=True)
        assert invalid.returncode == 2 and "--wallpaper requires --hd" in invalid.stderr
        classic = check(Path(output) / "classic", False)
        hd = check(Path(output) / "hd", True)
        dedicated = check(Path(output) / "hd_wallpaper", True, dedicated=True)
        assert classic == hd == dedicated
    print("Compat17 classic, HD and HD wallpaper layouts passed boot, registration, navigation and gameplay checks.")


if __name__ == "__main__":
    main()
