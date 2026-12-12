"""Prepare the original Digamma artwork for the iFruit phone's portrait display."""

from math import ceil
from pathlib import Path

from PIL import Image


PHONE_WIDTH = 864
PHONE_HEIGHT = 1536
TILE_SIZE = 128
# Round up to a BC7 block boundary so both square textures share the same
# pixels and block alignment where they overlap.
SKIN_HEIGHT = 4 * ceil(PHONE_HEIGHT * TILE_SIZE / (4 * PHONE_WIDTH))
SKIN_TILE_ROWS = (0, SKIN_HEIGHT - TILE_SIZE)
SKIN_TILE_TOPS = tuple(row * PHONE_WIDTH / TILE_SIZE for row in SKIN_TILE_ROWS)
SKIN_TEXTURES = {
    "pocket-black": ("vehicle_weapon_rocket_off", "vehicle_weapon_lmg_off"),
    "atomic-purple": ("vehicle_weapon_minigun", "vehicle_weapon_rocket"),
}


def prepare_skin(path):
    with Image.open(path) as artwork:
        # Trim unused glass above the controls to the phone aspect ratio.
        height = round(artwork.width * PHONE_HEIGHT / PHONE_WIDTH)
        if height > artwork.height:
            raise ValueError(f"Skin is too short for the gameplay layout: {path}")
        crop = artwork.crop((0, artwork.height - height, artwork.width, artwork.height))
        return crop.convert("RGBA").resize((TILE_SIZE, SKIN_HEIGHT), Image.Resampling.LANCZOS)


def skin_pieces(name):
    image = prepare_skin(Path(__file__).with_name("assets") / f"{name}.png")
    return tuple(image.crop((0, row, TILE_SIZE, row + TILE_SIZE)) for row in SKIN_TILE_ROWS)
