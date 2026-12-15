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

static uint8_t tiles[PS5_SKIN_TILES][16384], lid[65536];

static void check(const char *name, int expected, const char *output)
{
    int index = ps5_skin_find(name);
    assert(index >= 0 && !strcmp(name, ps5_skin_name(index)));
    int actual = ps5_skin_decode(index, tiles, lid);
    if (actual != expected) fprintf(stderr, "%s: expected %d, got %d\n", name, expected, actual);
    assert(actual == expected);
    if (output) {
        FILE *file = fopen(output, "wb");
        assert(file && fwrite(tiles, sizeof tiles, 1, file) == 1);
        assert(fwrite(lid, sizeof lid, 1, file) == 1 && !fclose(file));
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    ps5_skins_init(".");
    int n = atoi(argv[1]);
    assert(ps5_skins_count() == n + 6 && !ps5_skins_scan());
    assert(ps5_skin_find("a panel") == 0 && ps5_skin_find("missing") == -1);
    assert(ps5_skin_decode(-1, tiles, lid) == -1 && ps5_skin_decode(n + 6, tiles, lid) == -1);
    assert(ps5_skin_decode(0, tiles, NULL) == -1 && ps5_skin_decode(0, NULL, lid) == -1);
    check("Shell", 1, "shell.bc7");
    check("window", 1, "window.bc7");
    check("stripes", 1, "stripes.bc7");
    check("a panel", 0, "panel.bc7");
    check("tall", 0, "tall.bc7");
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
    assert(ps5_skin_decode(0, tiles, lid) == -1);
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
    from theme_art import SKINS, lower_panel, skin_lid, skin_pieces, sp_artwork

    # Backing pictures reuse existing slots. The originals must still hold
    # *every* source column and row, including those beside each join.
    def stitch(tiles):
        assert len(tiles) == 9
        return np.vstack([np.hstack([np.asarray(t) for t in tiles[i:i+3]])
                          for i in (0, 3, 6)])

    for label, source in SKINS:
        panel = stitch(skin_pieces(source))
        lid = np.asarray(skin_lid(source))
        assert panel.shape == (384, 384, 4) and lid.shape == (256, 256, 4), label
        if source == "rayquaza-sp":
            shell = sp_artwork()
            for actual, box in ((lid, (0, 0, 864, 696)), (panel, (0, 672, 864, 1536))):
                expected = shell.crop(box).resize(actual.shape[:2], Image.Resampling.LANCZOS)
                assert np.array_equal(actual, np.asarray(expected)), label
            assert decode_bc7_mode6(bc7(lid), 64, 64)[39:202, 30:226, :3].max() <= 12
        else:
            assert lid[:, :, :3].max() == 0 and lid[:, :, 3].min() == 255
            if source:
                assert np.array_equal(panel, np.asarray(lower_panel(source, (384, 384)))), label
            else:
                assert panel[:, :, :3].max() == 0 and panel[:, :, 3].min() == 255
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        skins = work / "skins"
        skins.mkdir()
        (skins / "directory.png").mkdir()
        (skins / "junk.png").write_bytes(b"invalid image")
        (skins / "incomplete.png").write_bytes((ROOT / "assets/pikachu.png").read_bytes()[:-1])
        Image.new("RGB", (8, 8)).save(skins / "small.png")
        Image.new("RGB", (64, 128), "blue").save(skins / "unsupported.png")
        panel = Image.new("RGBA", (384, 684), (255, 255, 255, 0))
        panel.paste((255, 0, 0, 255), (0, 348, 192, 684))
        panel.paste((0, 0, 255, 255), (192, 348, 384, 684))
        # Single-texel stripes across tile boundaries detect downsampling or gaps.
        panel.paste((255, 255, 255, 255), (127, 348, 128, 684))
        panel.paste((255, 255, 255, 255), (0, 556, 384, 557))
        panel.save(skins / "a panel.png")
        Image.new("RGB", (384, 384), "white").save(skins / "tall.png")
        shell = Image.new("RGBA", (240, 420), (0, 128, 0, 255))
        shell.paste((0, 0, 0, 0), (40, 25, 200, 135))
        shell.save(skins / "window.PNG")
        # A shell in phone units. The white hinge must reach both sides of
        # the split, and individual texels at x=127 and y=256 must survive.
        shell = Image.new("RGBA", (800, 1536), (0, 128, 0, 255))
        shell.paste((0, 0, 0, 0), (70, 108, 730, 548))
        shell.paste("white", (0, 672, 800, 696))
        shell.paste("white", (254, 700, 256, 1536))
        shell.paste("white", (0, 1248, 800, 1250))
        shell.save(skins / "stripes.png")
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
        for name in ("panel", "tall", "shell", "window", "stripes"):
            data = (work / (name + ".bc7")).read_bytes()
            assert len(data) == 9 * 16384 + 65536
            lid = decode_bc7_mode6(data[-65536:], 64, 64)
            panel = stitch([decode_bc7_mode6(data[i:i+16384], 32, 32) for i in range(0, 9*16384, 16384)])
            assert panel.shape == (384, 384, 4)
            assert panel[:, :, 3].min() >= 254 and lid[:, :, 3].min() >= 254, name
            if name in ("panel", "tall"):
                assert lid[:, :, :3].max() <= 1
                assert panel[:48, :, :3].max() <= 1
                if name == "tall":
                    assert panel[48:, 24:360, :3].min() >= 254
                    assert panel[:, :24, :3].max() <= 1 and panel[:, 360:, :3].max() <= 1
                else:
                    assert panel[48:, :124, 0].min() >= 254 and panel[48:, 192:, 2].min() >= 254
                    assert panel[48:252, 127, 1].min() >= 254
                    assert panel[48:252, 126, 1].max() <= 1 and panel[48:252, 128, 1].max() <= 1
                    assert panel[256, 128:, :3].min() >= 254 and panel[257, 128:, 1].max() <= 1
            else:
                assert lid[39:202, 30:226, :3].max() <= 12, name
                assert lid[80, 16, 1] >= 60 and panel[211, 162, 1] >= 50, name
                if name == "window":
                    assert lid[38, 128, 1] >= 120 and lid[202, 128, 1] >= 120
                    assert lid[80, 29, 1] >= 120 and lid[80, 226, 1] >= 120
                if name == "stripes":
                    assert lid[248:, 12:244, 0].min() >= 254 and lid[246, 128, 0] <= 1
                    assert panel[:10, 16:368, 0].min() >= 254 and panel[11, 192, 0] <= 1
                    assert panel[16:, 127, 0].min() >= 254 and panel[16:256, 126, 0].max() <= 1
                    assert panel[256, 16:368, 0].min() >= 254 and panel[257, 128:368, 0].max() <= 1
        print(f"PS5 PNG loader passed for {len(panels)} lower panels, 384x384 controls, 256x256 lid, "
              "discovery, replacement, invalid files, BC7 order and LCD alignment.")


if __name__ == "__main__":
    main()
