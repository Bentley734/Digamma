"""Prepare the original Digamma artwork for the iFruit phone's portrait display."""

from pathlib import Path

from PIL import Image


PHONE_WIDTH = 864
PHONE_HEIGHT = 1536
TILE_SIZE = 128
# Tile positions are in phone coordinates. The lower deck is a 3x3
# square. An SP needs the entire height, so the same slots serve a 2x4
# layout with overlapping rows aligned to BC7 blocks.
SP_ROWS = (0, 112, 216, 328)
PANEL_GRID = tuple((x * 288, 672 + y * 288, 288) for y in range(3) for x in range(3))
SP_GRID = tuple((x * 432, row * 432 // TILE_SIZE, 432) for row in SP_ROWS for x in range(2))

ROOT = Path(__file__).resolve().parent
PHONE_ICON = str(ROOT / "icon.png")
# IDs 0..2 match the original PS5 preferences. The original purple file is pink.
SKINS = (
    ("Pocket Black", "pocket-black"), ("Atomic Pink", "atomic-purple"),
    ("Plain", None), ("Pikachu", "pikachu"), ("Bulbasaur", "bulbasaur"),
    ("Charmander", "charmander"), ("Squirtle", "squirtle"), ("Rayquaza SP", "rayquaza-sp"),
) + tuple((name, "pc/skins/" + name) for name in (
    "Atomic Purple", "GB Horror", "GBC Berry", "GBC Crystal", "GBC Dandelion",
    "GBC Grape", "GBC Kiwi", "Pocket White", "Pokémon Yellow"))


def lower_panel(name, size):
    # Read directly from the full-resolution source. Only controls occupy
    # this region of the phone, so no pixels are spent on empty glass.
    path = ROOT / name if "/" in name else ROOT / "assets" / name
    with Image.open(path.with_suffix(".png")) as artwork:
        height = round(artwork.width * size[1] / size[0])
        if height > artwork.height:
            raise ValueError(f"Skin is too short for the gameplay layout: {path}")
        crop = artwork.crop((0, artwork.height - height, artwork.width, artwork.height))
        return crop.convert("RGBA").resize(size, Image.Resampling.LANCZOS)


def compat_skin_pieces(name):
    # Compat17 paints exactly two square tiles. Split the lower half of
    # the screen vertically, compensating for each portrait box at draw time.
    image = lower_panel(name, (256, 228)).resize((256, 128), Image.Resampling.LANCZOS)
    return tuple(image.crop((x, 0, x + TILE_SIZE, TILE_SIZE)) for x in (0, TILE_SIZE))


def skin_pieces(name):
    if not name:
        return (Image.new("RGBA", (TILE_SIZE, TILE_SIZE), "black"),) * len(PANEL_GRID)
    if name == "rayquaza-sp":
        with Image.open(ROOT / "assets/rayquaza-sp.png") as artwork:
            shell = artwork.convert("RGB")
        shell = shell.crop(shell.getbbox()).resize((800, PHONE_HEIGHT), Image.Resampling.LANCZOS)
        image = Image.new("RGBA", (PHONE_WIDTH, PHONE_HEIGHT), "black")
        image.paste(shell, (32, 0))
        if max(v for _, v in image.convert("RGB").crop((102, 108, 762, 548)).getextrema()) > 12:
            raise ValueError("Check the Rayquaza SP screen placement")
        # Three extra black rows complete the last BC7 block at the bottom.
        image = image.crop((0, 0, PHONE_WIDTH, 1539)).resize((256, 456), Image.Resampling.LANCZOS)
        origins = [(x, y) for y in SP_ROWS for x in (0, TILE_SIZE)]
    else:
        image = lower_panel(name, (384, 384))
        origins = [(x, y) for y in (0, 128, 256) for x in (0, 128, 256)]
    tiles = [image.crop((x, y, x + TILE_SIZE, y + TILE_SIZE)) for x, y in origins]
    if len(tiles) < len(PANEL_GRID):
        tiles.append(Image.new("RGBA", (TILE_SIZE, TILE_SIZE), "black"))
    return tuple(tiles)


def write_art(path):
    """Nine mutable shell textures are registered, regardless of collection size."""
    from phonekit import picture
    from ps5_wallpaper import wallpaper
    import numpy as np

    def encode(image):
        data = picture.bc7(np.asarray(image, dtype=np.uint8))
        assert len(data) == TILE_SIZE**2
        rows = (",".join(map(str, data[i:i+64])) for i in range(0, len(data), 64))
        return "{\n" + ",\n".join(rows) + "\n}"

    with path.open("w", encoding="utf-8") as out:
        print("#pragma once\n#include <stdint.h>", file=out)
        print("static const char *const skin_names[] = {", file=out)
        for label, _ in SKINS:
            print(f'    "{label}",', file=out)
        print("};\nstatic const uint8_t shells[][%d][16384] = {" % len(PANEL_GRID), file=out)
        for _, name in SKINS:
            print("{", ",".join(map(encode, skin_pieces(name))), "},", file=out)
        print("};\nstatic const uint8_t wallpapers[][16384] = {", file=out)
        for i in range(8):
            print(encode(wallpaper(i)), ",", file=out)
        print("};", file=out)
