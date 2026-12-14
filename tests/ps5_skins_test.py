"""Exercise the PS5 PNG picker and validate its BC7 tiles with FruitBasket's decoder."""

import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
DRIVER = r"""
#include "ps5_skins.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t tiles[PS5_SKIN_TILES][16384];

static void check(const char *name, int expected, const char *output)
{
    int index = ps5_skin_find(name);
    assert(index >= 0 && !strcmp(name, ps5_skin_name(index)));
    int actual = ps5_skin_decode(index, tiles);
    if (actual != expected) fprintf(stderr, "%s: expected %d, got %d\n", name, expected, actual);
    assert(actual == expected);
    if (output) {
        FILE *file = fopen(output, "wb");
        assert(file && fwrite(tiles, sizeof tiles, 1, file) == 1 && !fclose(file));
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    ps5_skins_init(".");
    int n = atoi(argv[1]);
    assert(ps5_skins_count() == n + 5 && !ps5_skins_scan());
    assert(ps5_skin_find("a panel") == 0 && ps5_skin_find("missing") == -1);
    assert(ps5_skin_decode(-1, tiles) == -1 && ps5_skin_decode(n + 5, tiles) == -1);
    check("a panel", 0, "panel.bc7");
    check("tall", 0, "tall.bc7");
    check("Shell", 1, "shell.bc7");
    check("window", 1, "window.bc7");
    check("unsupported", -1, NULL);
    for (int i = 0; i < n; ++i) {
        char name[64];
        snprintf(name, sizeof name, "Custom %d", i);
        check(name, 0, NULL);
    }
    assert(!rename("incoming.png", "skins/00 Test.PNG"));
    assert(ps5_skins_scan() && !ps5_skins_scan());
    assert(ps5_skin_find("a panel") == 1);
    check("00 Test", 1, NULL);
    assert(!rename("skins/00 Test.PNG", "old.png"));
    assert(!rename("skins/a panel.png", "skins/00 Test.PNG"));
    assert(ps5_skins_scan() && !ps5_skins_scan() && ps5_skin_find("a panel") < 0);
    check("00 Test", 0, NULL);
    assert(!rename("skins/00 Test.PNG", "gone.png"));
    assert(ps5_skin_decode(0, tiles) == -1);
    assert(ps5_skins_scan() && ps5_skin_find("00 Test") == -1);
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    parser.add_argument("--fruitbasket", type=Path, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.fruitbasket.resolve() / "sdk/layout"))
    import numpy as np
    from phonekit.picture import bc7, decode_bc7_mode6
    sys.path.insert(0, str(ROOT))
    from theme_art import SKINS, compat_skin_pieces, skin_pieces

    # Check every decoded pixel in the overlap, including the four-way
    # crossings. A simple concatenation would miss repeated or shifted art.
    def stitch(tiles, xs, ys, name):
        result = np.empty((ys[-1] + 128, xs[-1] + 128, 4), dtype=np.uint8)
        for row, y in enumerate(ys):
            for col, x in enumerate(xs):
                dest = result[y:y+128, x:x+128]
                tile = tiles[row * len(xs) + col]
                if col:
                    w = xs[col-1] + 128 - x
                    assert w >= 4 and np.array_equal(dest[:, :w], tile[:, :w]), (name, x, y, "left")
                if row:
                    h = ys[row-1] + 128 - y
                    assert h >= 4 and np.array_equal(dest[:h], tile[:h]), (name, x, y, "top")
                dest[:] = tile
        return result

    def decode_art(pieces):
        return [decode_bc7_mode6(bc7(np.asarray(tile)), 32, 32) for tile in pieces]

    panel_axis, pair, sp_rows = (0, 124, 248), (0, 124), (0, 108, 212, 320)
    for label, source in SKINS:
        if source:
            axes = (pair, sp_rows) if source == "rayquaza-sp" else (panel_axis, panel_axis)
            stitch(decode_art(skin_pieces(source)), *axes, label)
    for source in ("pocket-black", "atomic-purple"):
        stitch(decode_art(compat_skin_pieces(source)), pair, (0,), source)

    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        skins = work / "skins"
        skins.mkdir()
        (skins / "directory.png").mkdir()
        (skins / "junk.png").write_bytes(b"invalid image")
        (skins / "incomplete.png").write_bytes((ROOT / "assets/pikachu.png").read_bytes()[:-1])
        Image.new("RGB", (8, 8)).save(skins / "small.png")
        Image.new("RGB", (64, 128), "blue").save(skins / "unsupported.png")
        panel = Image.new("RGBA", (376, 669), (255, 255, 255, 0))
        panel.paste((255, 0, 0, 255), (0, 340, 188, 669))
        panel.paste((0, 0, 255, 255), (188, 340, 376, 669))
        # Single-texel stripes across tile boundaries detect downsampling or gaps.
        panel.paste((255, 255, 255, 255), (127, 340, 128, 669))
        panel.paste((255, 255, 255, 255), (0, 541, 376, 542))
        panel.save(skins / "a panel.png")
        Image.new("RGB", (376, 376), "white").save(skins / "tall.png")
        shell = Image.new("RGBA", (240, 420), (0, 128, 0, 255))
        shell.paste((0, 0, 0, 0), (40, 25, 200, 135))
        shell.save(skins / "window.PNG")
        shutil.copyfile(ROOT / "assets/rayquaza-sp.png", skins / "Shell.pNg")
        shutil.copyfile(skins / "Shell.pNg", work / "incoming.png")
        panels = [p for p in (ROOT / "assets").glob("*.png") if p.stem != "rayquaza-sp"]
        panels += list((ROOT / "pc/skins").glob("*.png"))
        for i, path in enumerate(panels):
            shutil.copyfile(path, skins / f"Custom {i}.png")
        driver = work / "driver.c"
        driver.write_text(DRIVER, encoding="utf-8")
        binary = work / "skin-test.exe"
        subprocess.run([args.cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", ROOT,
                        driver, ROOT / "ps5_skins.c", ROOT / "frame.c", "-lm", "-o", binary], check=True)
        subprocess.run([binary, str(len(panels))], check=True, cwd=work)
        for name in ("panel", "tall", "shell", "window"):
            data = (work / (name + ".bc7")).read_bytes()
            assert len(data) == 9 * 16384
            tiles = [decode_bc7_mode6(data[i:i+16384], 32, 32) for i in range(0, len(data), 16384)]
            if name in ("panel", "tall"):
                panel = stitch(tiles, panel_axis, panel_axis, name)
                assert panel.shape == (376, 376, 4)
                assert panel[:44, :, :3].max() <= 1 and panel[:47, :120, :3].max() <= 1
                if name == "tall":
                    assert panel[47:, 23:352, :3].min() >= 254
                    assert panel[:, :23, :3].max() <= 1 and panel[:, 352:, :3].max() <= 1
                else:
                    assert panel[47:, :124, 0].min() >= 254 and panel[47:, 188:, 2].min() >= 254
                    assert panel[48:248, 127, 1].min() >= 254
                    assert panel[48:248, 126, 1].max() <= 1 and panel[48:248, 128, 1].max() <= 1
                    assert panel[248, 128:, :3].min() >= 254 and panel[249, 128:, 1].max() <= 1
            else:
                assert tiles[8][:, :, :3].max() <= 1
                sp = stitch(tiles, pair, sp_rows, name)
                assert sp[31:160, 29:223, :3].max() <= 12, name
                assert sp[80, 16, 1] >= 60 and sp[340, 108, 1] >= 50, name
                if name == "window":
                    assert sp[30, 128, 1] >= 120 and sp[160, 128, 1] >= 120
                    assert sp[80, 28, 1] >= 120 and sp[80, 223, 1] >= 120
        print(f"PS5 PNG loader passed for {len(panels)} lower panels, 376x376 controls, 252x448 SP, "
              "discovery, replacement, invalid files, overlapping BC7 tiles and LCD alignment.")


if __name__ == "__main__":
    main()
