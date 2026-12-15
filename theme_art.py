"""Prepare the original Digamma artwork for the iFruit phone's portrait display."""

from pathlib import Path

from PIL import Image


PHONE_WIDTH = 864
PHONE_HEIGHT = 1536
TILE_SIZE = 128
# All skins share the same coordinates. The lid overlaps the first row
# from behind so inward rounding cannot expose a line at the hinge.
PANEL_TOP = 672
LID_BOTTOM = 696
PANEL_GRID = tuple((x * 288, PANEL_TOP + y * 288, 288, 288) for y in range(3) for x in range(3))


def skin_layer(prefix, textures, lid, *, preview=False):
    """Each borrowed tile has one position, regardless of skin or game scale."""
    from phonekit import ui

    def image(name, texture, x, y, w, h):
        layout = ui.LP(w, h, ha="HALIGN_LEFT", m=(x, y, 0, 0))
        return ui.image(name, texture, layout, fill=w != h)

    scale = 6 if preview else 1
    left, top = (564, 8) if preview else (0, 0)
    cap = image(prefix + "Lid", lid, left, top, PHONE_WIDTH / scale, LID_BOTTOM / scale)
    backing, front = [], []
    # Four phone units cover a full pixel even on a quarter-size phone.
    for i, (x, y, w, h) in enumerate(PANEL_GRID):
        x, y, w, h = left + x / scale, top + y / scale, w / scale, h / scale
        name = prefix + str(i)
        front.append(image(name, textures[i], x, y, w, h))
        dx = 4 if i % 3 == 1 else 0
        dy = 4 if i // 3 == 1 else 0
        if dx or dy:
            backing.append(image("Under" + name, textures[i], x-dx, y-dy, w+2*dx, h+2*dy))
    return ui.panel("Deck" + prefix, [cap, *backing, *front], ui.FILL())


ROOT = Path(__file__).resolve().parent
PHONE_ICON = str(ROOT / "icon.png")
# Same order as menu_style and the PC renderer's splash screens.
PC_STYLES = ("iphone", "iphone-dark", "liquid-glass", "liquid-glass-dark",
             "golden-hour", "vice-pink", "golden-hour-dark", "vice-pink-dark")


def launcher_image(key):
    pixels = (ROOT / "assets/pc-icons" / (key + ".rgba")).read_bytes()
    if len(pixels) != 256 * 256 * 4:
        raise ValueError("Invalid launcher dimensions: " + key)
    return Image.frombytes("RGBA", (256, 256), pixels)


def launcher_png(output):
    """Keep Vice Pink as the SDK's store artwork and built-in home tile."""
    output.mkdir(parents=True, exist_ok=True)
    path = output / "vice-pink.png"
    launcher_image("vice-pink").save(path)
    return str(path)


def launch_art(size, style=0):
    """Pack the entire PC portrait into a square BC7 slot. The UI fills 864x1536."""
    path = ROOT / "assets/pc-intro" / (PC_STYLES[style] + ".png")
    with Image.open(path) as image:
        if image.size != (PHONE_WIDTH, PHONE_HEIGHT):
            raise ValueError(f"Expected an {PHONE_WIDTH}x{PHONE_HEIGHT} PC launch screen in {path}")
        return image.convert("RGBA").resize((size, size), Image.Resampling.LANCZOS)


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


def sp_artwork():
    with Image.open(ROOT / "assets/rayquaza-sp.png") as artwork:
        shell = artwork.convert("RGB")
    shell = shell.crop(shell.getbbox()).resize((800, PHONE_HEIGHT), Image.Resampling.LANCZOS)
    image = Image.new("RGBA", (PHONE_WIDTH, PHONE_HEIGHT), "black")
    image.paste(shell, (32, 0))
    if max(v for _, v in image.convert("RGB").crop((102, 108, 762, 548)).getextrema()) > 12:
        raise ValueError("Check the Rayquaza SP screen placement")
    return image


def skin_lid(name):
    if name != "rayquaza-sp":
        return Image.new("RGBA", (256, 256), "black")
    return sp_artwork().crop((0, 0, PHONE_WIDTH, LID_BOTTOM)).resize((256, 256), Image.Resampling.LANCZOS)


def skin_pieces(name):
    if not name:
        return (Image.new("RGBA", (TILE_SIZE, TILE_SIZE), "black"),) * len(PANEL_GRID)
    if name == "rayquaza-sp":
        image = sp_artwork().crop((0, PANEL_TOP, PHONE_WIDTH, PHONE_HEIGHT))
        image = image.resize((384, 384), Image.Resampling.LANCZOS)
    else:
        image = lower_panel(name, (384, 384))
    return tuple(image.crop((x, y, x + TILE_SIZE, y + TILE_SIZE))
                 for y in (0, 128, 256) for x in (0, 128, 256))


def write_art(path):
    """One shared lid and nine lower tiles cover the entire collection."""
    from phonekit import picture
    from ps5_wallpaper import wallpaper
    import numpy as np

    def encode(image):
        data = picture.bc7(np.asarray(image, dtype=np.uint8))
        assert len(data) == image.width * image.height
        rows = (",".join(map(str, data[i:i+64])) for i in range(0, len(data), 64))
        return "{\n" + ",\n".join(rows) + "\n}"

    with path.open("w", encoding="utf-8") as out:
        print("#pragma once\n#include <stdint.h>", file=out)
        print("static const char *const skin_names[] = {", file=out)
        for label, _ in SKINS:
            print(f'    "{label}",', file=out)
        print("};", file=out)
        print("static const uint8_t launcher_icons[][65536] = {", file=out)
        for key in PC_STYLES:
            tile = picture.load_rgba(launcher_image(key), 256, 256, 0.5)
            print(encode(Image.fromarray(tile)), ",", file=out)
        print("};", file=out)
        print("static const uint8_t launch_displays[][65536] = {", file=out)
        for style in range(len(PC_STYLES)):
            print(encode(launch_art(256, style)), ",", file=out)
        print("};", file=out)
        print("static const uint8_t sp_lid[65536] =", encode(skin_lid("rayquaza-sp")), ";", file=out)
        print("static const uint8_t shells[][%d][16384] = {" % len(PANEL_GRID), file=out)
        for _, name in SKINS:
            print("{", ",".join(map(encode, skin_pieces(name))), "},", file=out)
        print("};\nstatic const uint8_t wallpapers[][16384] = {", file=out)
        for i in range(len(PC_STYLES)):
            print(encode(wallpaper(i)), ",", file=out)
        print("};", file=out)
