"""Verify the generated layout's public FruitBasket bindings and phone geometry."""

import argparse
import json
import math
import operator
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def check_picker(button, active, state, visible):
    """Exactly one visible title and ring, in the same order as the saved index."""
    from phonekit.game import kid, named, text

    titles = ("Match theme", "iPhone", "iPhone Dark", "Liquid Glass", "Liquid Glass Dark",
              "Golden Hour", "Vice Pink", "Golden Hour Dark", "Vice Pink Dark")
    shown = visible(button, state)
    assert {n for n in shown if n.startswith("IconChoice")} == {f"IconChoice{active}"}
    assert {"IconHeading", "IconRing", "IconName", "IconGrid", "AutoLabel"} <= shown
    row = named([button], f"IconChoice{active}")
    assert text(kid(named([row], "IconName"), "RawText")) == titles[active]


def check_library_focus(widget, attribute, values, visible):
    """The first visible action takes focus on entry, with or without a checkpoint."""
    from phonekit import ui
    from phonekit.game import kid, kids, text

    rows = kids(kid(widget("SP_Options_P0"), "Children"), "Item")
    names = [text(kid(row, "Name")) for row in rows]
    assert names[1:4] == ["ResumeRow_P0", "LibraryNotice", "Systems0_P0"]
    assert values(widget("ResumeGame_P0"), "HashParameter") == ["PAGE_1"]
    for row, available in ((rows[1], 1), (rows[3], 0)):
        assert "setFocus" in values(row, "Name")
        assert any(ui.TAKE in flags for flags in values(row, "Flags"))
        links = {text(kid(kid(item, "MemberPath"), "Path")): item
                 for item in kids(kid(kid(row, "BindingSet"), "LinkRequests"), "Item")}
        gate = links["BehaviorSet.Behaviors.setFocus.Enabled"]
        assert text(kid(kid(gate, "BindingSetup"), "Path")) == ui.INT(1)
        assert attribute(kid(kid(gate, "Converter"), "TargetValue"), "value") == available
        focus = links["BehaviorSet.Behaviors.setFocus.FocusIndex"]
        assert text(kid(kid(focus, "BindingSetup"), "Path")) == ui.FPAGE()
        convert = kid(focus, "Converter")
        assert attribute(convert, "Default") == 63
        entry, = kids(kid(convert, "Dictionary"), "Item")
        assert int(attribute(entry, "key")) == 0 and attribute(entry, "value") == 0
        first = "ResumeGame_P0" if available else "System0_P0"
        assert first in visible(row, {ui.INT(1): available})


def check_launch_layer(layer, background, field, code, attribute, values, visible):
    from phonekit import ui
    from phonekit.game import kid
    assert kid(layer, "DependencyLayoutParams") == kid(background, "DependencyLayoutParams")
    assert kid(layer, "LayoutParams") == ui.FILL()
    assert values(kid(layer, "SpecializedLayoutParams"), "Stretch") == ["FILL"]
    assert attribute(layer, "Alpha") == 0 and not visible(layer, {})
    for mode in (*range(17), 120, 150):
        assert bool(visible(layer, {ui.PAGE(): 0, field: mode})) == (mode == code)
    for page in range(1, 9):
        assert not visible(layer, {ui.PAGE(): page, field: code})


def check_light_surface(button, name, visible, field, *, packed=False):
    """Light cards keep the same labels and bindings on a single focus target."""
    from phonekit.game import find, kid, kids, named, text

    panel = named([button], name)
    labels = find([button], lambda node: node[1] == "Item" and kids(node, "RawText")
                  and not text(kid(node, "Name")).startswith("Light"))
    assert labels and not kids(panel, "BehaviorSet")
    for label in labels:
        copy = named([panel], "Light" + text(kid(label, "Name")))
        assert text(kid(copy, "RawText")) == text(kid(label, "RawText"))
        assert kids(copy, "BindingSet") == kids(label, "BindingSet")
    for value in range(16 if packed else 8):
        shown = visible(button, {field: value})
        assert (name in shown) == (value % 8 in (0, 4)), (text(kid(button, "Name")), value)


def check_skin_grid(widget, geometry, prefix, *, preview=False):
    """The original tiles stay at native positions. Only their backing images overlap."""
    import numpy as np
    from phonekit import ui
    from phonekit.game import kid, kids, text

    cols, ys, width, height = 3, (672, 960, 1248), 288, 288
    left, offset, divisor = (564, 8, 6) if preview else (0, 0, 1)
    deck = "Deck" + prefix
    group = widget(deck)
    # A hidden alternate deck can still paint on console. Check the raw
    # tree before applying opacity, and require a single unbound arrangement.
    assert not kids(group, "BindingSet")
    order = [text(kid(node, "Name")) for node in kids(kid(group, "Children"), "Item")]
    foreground, backing = [], []

    def check_tile(name, expected):
        node = widget(name)
        params = kid(node, "LayoutParams")
        assert text(kid(params, "horizontalAlignment")) == "HALIGN_LEFT", name
        assert text(kid(params, "verticalAlignment")) == "VALIGN_TOP", name
        actual = geometry(node)
        assert all(math.isclose(a, b, abs_tol=1e-6) for a, b in zip(actual, expected)), (name, actual, expected)
        if expected[2] != expected[3]:
            assert text(kid(kid(node, "SpecializedLayoutParams"), "Stretch")) == "FILL", name
        assert not kids(node, "BindingSet"), name
        return text(kid(node, "TiledTextureId"))

    lid = prefix + "Lid"
    keys = {check_tile(lid, (left, offset, 864 / divisor, 696 / divisor))}
    for row, top in enumerate(ys):
        for col in range(cols):
            name = f"{prefix}{row * cols + col}"
            foreground.append(name)
            x, y = left + width * col / divisor, offset + top / divisor
            w, h = width / divisor, height / divisor
            key = check_tile(name, (x, y, w, h))
            assert key not in keys
            keys.add(key)
            if row != 1 and col != 1:
                continue
            dx, dy = (4 if col == 1 else 0), (4 if row == 1 else 0)
            box = (x - dx, y - dy, w + 2 * dx, h + 2 * dy)
            backing.append("Under" + name)
            assert check_tile(backing[-1], box) == key, name
    assert order == [lid] + backing + foreground, (deck, order)

    # At fractional pixel offsets, inward rounding can expose one-pixel cracks
    # even where two exact edges meet. Check the complete deck, including joins
    # at four-tile intersections, with and without the backing pass.
    for scale in (0.25, 0.517, 0.875):
        def bounds(x, y, w, h):
            return (slice(math.ceil(y * scale + .3), math.floor((y + h) * scale + .3)),
                    slice(math.ceil(x * scale + .7), math.floor((x + w) * scale + .7)))

        area = bounds(left, offset, 864 / divisor, 1536 / divisor)
        covered = np.zeros((area[0].stop, area[1].stop), dtype=bool)
        for name in [lid] + foreground:
            covered[bounds(*geometry(widget(name)))] = True
        assert not covered[area].all(), (deck, scale, "missing seam test case")
        for name in backing:
            covered[bounds(*geometry(widget(name)))] = True
        assert covered[area].all(), (deck, scale, "uncovered skin edge")
    return {deck, *order}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fruitbasket", type=Path, required=True)
    sdk = parser.parse_args().fruitbasket.resolve()
    sys.path.insert(0, str(sdk / "sdk/layout"))
    from phonekit import picture, ui
    from phonekit.app import _binding_limit
    from phonekit.game import find, kid, kids, named, text
    from phonekit.rbftree import parse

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
                    compare = {None: operator.eq, "GREATER_EQUAL": operator.ge, "LESS": operator.lt,
                               "LESS_EQUAL": operator.le}[comparison]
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

    with tempfile.TemporaryDirectory() as output:
        target = Path(output)
        subprocess.run([sys.executable, ROOT / "layout.py", target], check=True,
                       env={**os.environ, "FRUITBASKET": str(sdk)})
        _, tree = parse((target / "rbf/screen.rbf").read_bytes())
        assert max(_binding_limit(tree).values()) <= 32
        manifest = json.loads((target / "app.json").read_text(encoding="utf-8"))
        assert manifest["slug"] == "digamma" and manifest["version"] == "0.4.19"
        assert tuple(map(int, manifest["fruitbasket"].split("."))) >= (0, 2, 5) and manifest["depends"] == []
        header = (target / "app_gen.h").read_text(encoding="utf-8")
        assert "#define APP_SINGLE 1" in header
        assert (target / "icon.bc7").stat().st_size == 16384
        pictures = (target / "pictures.h").read_text(encoding="ascii")
        # Both static SDK icons must encode the original Vice Pink artwork.
        from PIL import Image
        source_icon = Image.frombytes("RGBA", (256, 256), (ROOT / "assets/pc-icons/vice-pink.rgba").read_bytes())
        # Match FruitBasket's visible diameter, even if a source has transparent margins.
        listing = picture.load_rgba(source_icon, 128, 128, 0.22)
        tile = picture.load_rgba(source_icon, 256, 256, 0.5)
        for image in (listing, tile):
            mid = len(image) // 2
            assert image[mid, :, 3].min() >= 128 and image[:, mid, 3].min() >= 128
        assert (target / "icon.bc7").read_bytes() == picture.bc7(listing)
        launcher = picture.bc7(tile)
        with Image.open(ROOT / "assets/pc-intro/iphone.png") as art:
            portrait = art.convert("RGBA").resize((256, 256), Image.Resampling.LANCZOS)
            splash = picture.bc7(picture.load_rgba(portrait, 256, 256))
        for slot, expected in ((0, splash), (14, launcher)):
            pixels = re.search(rf"PIC{slot}\[65536\] = \{{([\d,]+)\}};", pictures)
            assert pixels and bytes(map(int, pixels[1].split(","))) == expected
        assert "#define APP_ICON_GLYPH " in pictures
        picture_table = next(line for line in pictures.splitlines() if "APP_PICS[" in line)
        assert "static const struct app_pic APP_PICS[15]" in picture_table
        assert picture_table.endswith("{0x0000000000000000ull, 256, 256, 0x62, 65536, PIC14}};")

        def widget(name):
            return named(tree, name)

        # Match the actual texture used in the RBF to the SDK's generated picture table.
        slots = ("DISPLAY", *(f"SHELL{i}" for i in range(9)), "WALLPAPER", "THUMBNAIL", "ICONS", "LID")
        images = ("FitSP", *(f"Shell{i}" for i in range(9)), "MenuWallpaper", "SlotImage", "IconGrid", "ShellLid")
        assert len({texture(widget(name)) for name in images}) == len(images)
        for index, (slot, name) in enumerate(zip(slots, images)):
            assert f"#define PIC_{slot} {index}" in header
            key = picture.key(texture(widget(name)))
            side = 256 if slot in ("DISPLAY", "LID") else 128
            assert f"0x{key:016x}ull, {side}, {side}, 0x62, {side**2}, PIC{index}" in picture_table
        # Returning to a non-SP skin restores this exact registered black still.
        pixels = re.search(r"PIC13\[65536\] = \{([\d,]+)\};", pictures)
        black = picture.load_rgba(Image.new("RGBA", (256, 256), "black"), 256, 256)
        assert pixels and bytes(map(int, pixels[1].split(","))) == picture.bc7(black)
        art = (target / "ps5_art.h").read_text(encoding="utf-8")

        def packed_art(name):
            body = art.split(name + "[][65536] = {", 1)[1].split("};", 1)[0]
            rows = re.findall(r"\{([^{}]+)\}", body)
            assert len(rows) == 8
            return [bytes(map(int, row.split(","))) for row in rows]

        icons = packed_art("launcher_icons")
        screens = packed_art("launch_displays")
        atlas = Image.new("RGBA", (128, 128))
        for index, style in enumerate(("iphone", "iphone-dark", "liquid-glass", "liquid-glass-dark",
                                       "golden-hour", "vice-pink", "golden-hour-dark", "vice-pink-dark")):
            raw = (ROOT / "assets/pc-icons" / (style + ".rgba")).read_bytes()
            icon = Image.frombytes("RGBA", (256, 256), raw)
            assert icons[index] == picture.bc7(picture.load_rgba(icon, 256, 256, 0.5))
            cell = index + 1
            atlas.paste(icon.resize((34, 34), Image.Resampling.LANCZOS),
                        (5 + cell % 3 * 42, 5 + cell // 3 * 42))
            with Image.open(ROOT / "assets/pc-intro" / (style + ".png")) as image:
                portrait = image.convert("RGBA").resize((256, 256), Image.Resampling.LANCZOS)
            assert screens[index] == picture.bc7(picture.load_rgba(portrait, 256, 256))
        pixels = re.search(r"PIC12\[16384\] = \{([\d,]+)\};", pictures)
        assert pixels and bytes(map(int, pixels[1].split(","))) == picture.bc7(picture.load_rgba(atlas, 128, 128))
        names = re.findall(r'"([^"]+)"', art.split("};", 1)[0])
        assert len(names) == len(set(names)) == 17
        assert names[:3] == ["Pocket Black", "Atomic Pink", "Plain"]
        assert names[7:9] == ["Rayquaza SP", "Atomic Purple"]
        shells, wallpapers = art.split("const uint8_t wallpapers", 1)
        for section, tiles in ((shells, 17 * 9), (wallpapers, 8)):
            payload = section.split(" = {", 1)[1] if tiles == 8 else section.split("shells[][9][16384] = {", 1)[1]
            assert len(bytes(map(int, re.findall(r"\d+", payload)))) == tiles * 16384

        canvas = widget("GameplayCanvas")
        wallpaper = widget("MenuWallpaper")
        grid = widget("GRD_Content")
        layers = kids(kid(grid, "Children"), "Item")
        splash = widget("LaunchSplash")
        assert layers[-2:] == [canvas, splash] and layers[layers.index(widget("RECT_Background")) + 1] is wallpaper
        assert texture(splash) == texture(widget("FitSP"))
        check_launch_layer(splash, wallpaper, ui.INT(4), 2, attribute, values, visible)
        def check_gate(node, behavior, source, target, op=None):
            path = f"BehaviorSet.Behaviors.{behavior}.Enabled"
            assert behavior in values(kid(node, "BehaviorSet"), "Name")
            links = kid(kid(node, "BindingSet"), "LinkRequests")
            gate, = [g for g in kids(links, "Item") if values(g, "Path")[0] == path]
            assert values(gate, "Path") == [path, source]
            assert values(gate, "Operator") == ([op] if op else [])
            assert attribute(kid(kid(gate, "Converter"), "TargetValue"), "value") == target

        for name in ("GRD_Content", "SV_Options_P0", "SV_Options_P2", "SV_Options_P8"):
            check_gate(widget(name), "navigable", ui.INT(4), 3, "NOT_EQUAL")
        for name in ("ResumeGame", "OpenSettings", *(f"System{i}" for i in range(6))):
            check_gate(widget(name + "_P0"), "selectable", ui.INT(4), 2, "LESS")
        check_gate(widget("BTN_DIGAMMA_REFRESH_P0"), "selectable", ui.INT(4), 3, "NOT_EQUAL")
        for layer in (canvas, wallpaper):
            assert attribute(kid(layer, "DependencyLayoutParams"), "rowSpan") == 2
        # Play owns Circle. No native Back event may also navigate the page.
        assert not find(tree, lambda node: node[1] == "HashParameter" and text(node) == "PAGE_UP")
        assert not values(canvas, "HashParameter") and "focusable" not in values(canvas, "Name")
        assert not visible(canvas, {ui.PAGE(): 0, ui.INT(2): 105, ui.INT(6): 2})
        deck = check_skin_grid(widget, geometry, "Shell")
        # Examine *every* reference, even beneath Alpha=0 or Visible=false.
        # A second grid here was drawing Pocket Black in SP positions on PS5.
        for prefix, parent in (("Shell", canvas), ("SkinPreview", widget("SkinPreview"))):
            for i in [*range(9), "Lid"]:
                tile = texture(widget(f"Shell{i}"))
                refs = find([parent], lambda n: n[1] == "Item" and kids(n, "TiledTextureId")
                            and texture(n) == tile)
                expected = [f"{prefix}{i}"]
                if i in (1, 3, 4, 5, 7):
                    expected.insert(0, f"Under{prefix}{i}")
                assert [text(kid(n, "Name")) for n in refs] == expected
        assert not any("ShellSP" in name or "SkinPreviewSP" in name for name in values(grid, "Name"))

        # The frame is centered in a transparent square. Its visible pixels must
        # land in the right panel even where the square extends off the screen.
        for group, base, center, scales, fit in (
                ("Themed", 100, 389, (2, 3, 4), 826),
                ("SP", 110, 328, (1, 2, 3), 656),
                ("Plain", 120, 768, (2, 3, 4), 856)):
            for scale in (0, *scales, 5):
                shown = visible(canvas, {ui.PAGE(): 1, ui.INT(2): base + scale, ui.INT(6): 0})
                assert "GameplayBlack" in shown
                expected = deck.copy()
                if scale:
                    name = f"Fit{group}" if scale == 5 else f"Integer{group}{scale}"
                    expected.add(name)
                    frame = widget(name)
                    side = fit if scale == 5 else 256 * scale
                    assert geometry(frame) == (0, center - side // 2, side, side), name
                    assert text(kid(kid(frame, "LayoutParams"), "horizontalAlignment")) == "HALIGN_CENTER"
                    assert texture(frame) == texture(widget("FitSP"))
                prefixes = ("DeckShell", "UnderShell", "Shell", "Fit", "Integer")
                assert {n for n in shown if n.startswith(prefixes)} == expected

        for mode in (0, 1, 2):
            shown = visible(canvas, {ui.PAGE(): 1, ui.INT(2): 115, ui.INT(6): mode})
            assert ("ControllerOverlay" in shown) == (mode == 1)
            assert ("GameTools" in shown) == (mode == 2)
            assert ("SlotImage" in shown) == (mode == 2)
        for name, slot in (("GameplayStatus", 5), ("CartridgeTitle", 0), ("ControlRow1", 3),
                           ("ControlRow2", 4), ("ControlRow3", 8), ("ControlRow4", 9),
                           ("ControlRow5", 7), ("AudioShortcut", 2), ("ToolsGame", 0),
                           ("SlotInformation", 1), ("ToolActions", 4)):
            caption(canvas, name, slot)
        assert texture(widget("ToolsSky")) == texture(wallpaper)
        # The phone centers raw-width widgets with stretch alignment, even
        # with an explicit left margin. Check the actual horizontal anchors.
        for name in ("SlotImage", "SlotInformation", "ToolsPreview"):
            assert text(kid(kid(widget(name), "LayoutParams"), "horizontalAlignment")) == "HALIGN_LEFT", name
        assert geometry(widget("SlotImage"))[2:] == (316, 316)
        assert sum(geometry(widget("SlotImage"))[::2]) <= geometry(widget("SlotInformation"))[0]
        for meter in ("ToolsVolume", "METER_Volume"):
            assert values(widget(meter), "Path") == ["Value", ui.INT(5), "Maximum", ui.INT(1)]

        # Tools are driven by the emulation pad. Only the cursor row should light up.
        bottom = 0
        for name in ("ToolsPreview", *(f"Tool{i}" for i in range(6)), "ToolHints"):
            left, top, width, height = geometry(widget(name))
            assert 0 <= left < left + width <= 864 and bottom <= top < top + height <= 1536, name
            bottom = top + height
        for i, slot in enumerate((6, 7, 8, 9, 2, 3)):
            row = widget(f"Tool{i}")
            caption(row, "ToolLabel", slot)
            for name in ("ToolMark", "ToolTitle", "ToolLabel"):
                params = kid(named([row], name), "LayoutParams")
                assert text(kid(params, "horizontalAlignment")) == "HALIGN_LEFT"
            marker = geometry(named([row], "ToolMark"))
            title = geometry(named([row], "ToolTitle"))
            assert marker[0] + marker[2] < title[0]
            for cursor in range(6):
                shown = visible(row, {ui.INT(0): cursor})
                assert ("ToolMark" in shown) == ("ToolFocus" in shown) == (cursor == i)

        home, library, settings = (widget(f"SV_Options_P{i}") for i in (0, 2, 8))
        # The SDK splits library page bounds between a wrapper and its scroll view.
        for page in range(9):
            shown = visible(grid, {ui.PAGE(): page})
            assert ("SV_Options_P0" in shown) == (page == 0)
            assert ("GameplayCanvas" in shown) == (page == 1)
            assert ("SV_Options_P2" in shown) == (2 <= page <= 7)
            assert ("SV_Options_P8" in shown) == (page == 8)
        assert values(home, "HashParameter") == [*(f"PAGE_{n}" for n in range(1, 9)), "DIGAMMA_REFRESH"]
        assert values(widget("ResumeTitle"), "RawText") == ["Quick Resume"]
        caption(widget("ResumeGame_P0"), "ResumeGameName", 7)
        check_library_focus(widget, attribute, values, visible)
        assert values(widget("OpenSettings_P0"), "HashParameter") == ["PAGE_8"]
        check_light_surface(widget("OpenSettings_P0"), "LightTile", visible, ui.INT(6))
        for i, slot in enumerate((0, 1, 2, 3, 4, 6)):
            tile = widget(f"System{i}_P0")
            assert values(tile, "HashParameter") == [f"PAGE_{i+2}"]
            caption(tile, "CartridgeCount", slot)
            check_light_surface(tile, "LightTile", visible, ui.INT(6))
        for enabled in (0, 1):
            assert ("ResumeGame_P0" in visible(home, {ui.PAGE(): 0, ui.INT(1): enabled})) == bool(enabled)
            for node, page, notice in ((home, 0, "LibraryNotice"), (settings, 8, "SettingsNotice")):
                assert (notice in visible(node, {ui.PAGE(): page, ui.INT(4): enabled})) == bool(enabled)
                caption(node, notice + "Text", 5)

        caption(library, "SystemHeading", 7)
        caption(library, "CartridgeRange", 5)
        carts = [f"CART{i}" for i in range(5)]
        actions = ["PREV", "NEXT", "REFRESH", *carts]
        for event in actions:
            check_gate(widget(f"BTN_DIGAMMA_{event}_P2"), "selectable", ui.INT(4), 3, "NOT_EQUAL")
        assert values(library, "HashParameter") == [f"DIGAMMA_{event}" for event in actions]
        assert "Play selected cartridge" not in values(library, "RawText")
        for i, event in enumerate(carts):
            button = widget(f"BTN_DIGAMMA_{event}_P2")
            assert values(button, "HashParameter") == [f"DIGAMMA_{event}"]
            assert "selectable" in values(button, "Name") and "focus" not in values(button, "Name")
            caption(button, "CartridgeName", i)
            check_light_surface(button, "LightCartridge", visible, ui.INT(6))
        for count in range(6):
            shown = visible(library, {ui.PAGE(): 2, ui.INT(0): count})
            expected = {f"BTN_DIGAMMA_{event}_P2" for event in carts[:count]}
            assert {n for n in shown if n.startswith("BTN_DIGAMMA_CART")} == expected
            assert ("PlayGuide" in shown) == bool(count)

        options = (("STYLE", 7), ("ICON", None), ("THEME", 0), ("SCALING", 1), ("OUTPUT", 2),
                   ("BUTTONS", 3), ("LOCK", None), ("SPEED", 8), ("FAST_KEY", 6), ("AUDIO", 4), ("VOLUME", 9))
        events = ["REFRESH", "PREV", "NEXT", *carts, *(event for event, _ in options)]
        assert re.findall(r"\bEV_DIGAMMA_([A-Z0-9_]+)", header) == events
        rows = kids(kid(widget("SP_Options_P8"), "Children"), "Item")
        groups = [text(kid(row, "Name")) for row in rows if kids(row, "BehaviorSet")]
        assert groups == [f"Nav_DIGAMMA_{event}_P8" for event, _ in options]
        assert "setFocus" in values(widget(groups[0]), "Name")
        for event, slot in options:
            volume = event == "VOLUME"
            button = widget("BTN_Volume_P8" if volume else f"BTN_DIGAMMA_{event}_P8")
            if event == "ICON":
                assert geometry(named([button], "IconGrid")) == (517, 5, 192, 192)
                for i in range(9):
                    check_picker(button, i, {ui.INT(0): i}, visible)
                    choice = named([button], f"IconChoice{i}")
                    assert geometry(named([choice], "IconRing")) == (520 + i % 3 * 63, 8 + i // 3 * 63, 60, 60)
            elif event == "LOCK":
                assert text(kid(named([button], "SettingTitle"), "RawText")) == "Control lock"
                for style in range(8):
                    for shape in range(3):
                        for off in (0, 1):
                            shown = visible(button, {ui.INT(2): shape + off * 4, ui.INT(6): style})
                            assert ("LockOn" in shown) == (not off)
                            assert ("LockOff" in shown) == bool(off)
                            if style in (0, 4):
                                assert ("LightLockOn" in shown) == (not off)
                                assert ("LightLockOff" in shown) == bool(off)
            else:
                caption(button, "TXT_Volume" if volume else "SettingValue", slot)
            if not volume and event != "ICON":
                check_light_surface(button, "LightSetting", visible, ui.INT(6))
            # A focusable outside a navigable group can be skipped by the D-pad.
            group = widget(f"Nav_DIGAMMA_{event}_P8")
            assert kids(kid(group, "Children"), "Item") == [button]
            assert "navigable" in values(kid(group, "BehaviorSet"), "Name")
            assert not any("WRAPPING_X" in flag for flag in values(group, "Flags"))
            for behavior in ("adjust", "selectable"):
                check_gate(button, behavior, ui.FPAGE(), 8)
            assert {"focusable", "selectable", "adjust"} <= set(values(button, "Name"))
            assert values(button, "HashParameter") == ["DIGAMMA_" + event] * 2
        preview = widget("SkinPreview")
        tiles = check_skin_grid(widget, geometry, "SkinPreview", preview=True)
        for value in (0, 1, 2):
            assert visible(preview, {ui.INT(2): value}) & tiles == tiles
        for i in [*range(9), "Lid"]:
            assert texture(widget(f"SkinPreview{i}")) == texture(widget(f"Shell{i}"))

    print("Digamma PS5 layout checks passed for gameplay, artwork, game tools, menus and settings.")


if __name__ == "__main__":
    main()
