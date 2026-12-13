"""Verify the generated layout's public FruitBasket bindings and phone geometry."""

import argparse
import json
import operator
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fruitbasket", type=Path, required=True)
    sdk = parser.parse_args().fruitbasket.resolve()
    sys.path.insert(0, str(sdk / "sdk/layout"))
    from phonekit import ui
    from phonekit.game import find, kid, kids, named, text
    from phonekit.rbftree import parse

    def attribute(node, name, default=None):
        for item in node[3]:
            if item[0] != "A" or item[1] != name:
                continue
            kind, data = item[2:]
            if kind == 0x10:
                return struct.unpack("<q", data)[0]
            if kind == 0x60:
                return data[2:].decode("ascii")
            return kind == 0x20
        return default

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
        manifest = json.loads((target / "app.json").read_text(encoding="utf-8"))
        assert manifest["slug"] == "digamma" and manifest["version"] == "0.3.4"
        assert tuple(map(int, manifest["fruitbasket"].split("."))) >= (0, 2, 5) and manifest["depends"] == []
        assert "PIC_DISPLAY 0" in (target / "app_gen.h").read_text(encoding="utf-8")
        assert (target / "icon.bc7").stat().st_size == 16384
        pictures = (target / "pictures.h").read_text(encoding="ascii")
        assert "#define APP_ICON_GLYPH " in pictures
        picture_table = next(line for line in pictures.splitlines() if "APP_PICS[" in line)
        assert " 256, 256, 0x62, 65536, PIC0}" in picture_table
        assert picture_table.endswith("{0x0000000000000000ull, 256, 256, 0x62, 65536, PIC5}};")

        canvas = named(tree, "GameplayCanvas")
        grid = named(tree, "GRD_Content")
        assert kids(kid(grid, "Children"), "Item")[-1] is canvas
        assert attribute(kid(canvas, "DependencyLayoutParams"), "rowSpan") == 2
        # Circle is a game button on the play page (keep_circle): no back to PAGE_UP, an L1 + R3 hint instead
        assert not find(tree, lambda node: node[1] == "HashParameter" and text(node) == "PAGE_UP")
        assert "ExitHintText" in visible(canvas, {ui.PAGE(): 1, ui.INT(2): 109, ui.INT(6): 0})
        assert "ExitHintText" not in visible(canvas, {ui.PAGE(): 1, ui.INT(2): 109, ui.INT(6): 1})

        names = visible(canvas, {ui.PAGE(): 0, ui.INT(2): 109, ui.INT(6): 1})
        assert names == set()
        for hints in (0, 1):
            names = visible(canvas, {ui.PAGE(): 1, ui.INT(2): 121, ui.INT(1): 1, ui.INT(6): hints})
            assert {"GameplayBlack", "Skin0Tile0", "Skin0Tile1", "IntegerThemed3"} <= names, names
            assert ("ControllerOverlay" in names) == bool(hints)
            assert "FitThemed" not in names and "Skin1Tile0" not in names
        names = visible(canvas, {ui.PAGE(): 1, ui.INT(2): 197, ui.INT(1): 1, ui.INT(6): 0})
        assert {"GameplayBlack", "FitPlain"} <= names, names
        assert not any(name.startswith(("Integer", "Skin")) for name in names)

        home = named(tree, "SV_Options_P0")
        for resume in (0, 1):
            names = visible(home, {ui.PAGE(): 0, ui.INT(1): resume,
                                   ui.INT(2): 0, ui.INT(4): 0})
            assert ("ResumeGame_P0" in names) == bool(resume), names
            assert "OpenSettings_P0" in names
        open_settings = named(tree, "OpenSettings_P0")
        assert find([open_settings], lambda node: node[1] == "HashParameter" and text(node) == "PAGE_8")
        settings = named(tree, "SV_Options_P8")
        assert not visible(settings, {ui.PAGE(): 0})
        assert visible(settings, {ui.PAGE(): 8, ui.INT(4): 0})
        settings_events = (("THEME", 0), ("SCALING", 1), ("OUTPUT", 2),
                           ("BUTTONS", 3), ("AUDIO", 4), ("SPEED", 6), ("FAST_KEY", 7))
        for event, slot in settings_events:
            button = named(tree, f"BTN_DIGAMMA_{event}_P8")
            # Each option has one text node and one value binding. A failed
            # binding or page-transition delay cannot reveal two captions.
            assert len(find([button], lambda node: node[1] == "RawText")) == 1
            paths = [text(item) for item in find([button], lambda node: node[1] == "Path")]
            assert paths.count(ui.TEXT(slot)) == 1
            assert not any(path in paths for path in (ui.INT(2), ui.INT(5), ui.FPAGE()))
        library = named(tree, "SV_Options_P2")
        library_heading = named([library], "SystemHeading")
        for page in range(2, 8):
            assert "SystemHeading" in visible(library, {ui.PAGE(): page})
        paths = {text(item) for item in find([library_heading], lambda node: node[1] == "Path")}
        assert ui.TEXT(7) in paths and ui.INT(2) not in paths

    print("Digamma layout checks passed for gameplay, controller overlays, and single-caption settings.")


if __name__ == "__main__":
    main()
