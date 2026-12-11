"""Generate Digamma's original artwork and pack skins into square BC7 textures."""

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


THEME_WIDTH = 660
THEME_HEIGHT = 1104
THEME_TOP = 72
TEXTURE_SIZE = 256
GAME_BOX = (8, 4, 248, 124)  # Whole BC7 blocks inside the blank glass, above the artwork.
ASSETS = {
    "pocket_black": ("pocket-black.png", "#2b3239", "#475564", "#9de0c5"),
    "atomic_purple": ("atomic-purple.png", "#483057", "#6b4c83", "#d9b4f3"),
}


def default_icon():
    icon = Image.new("RGBA", (TEXTURE_SIZE, TEXTURE_SIZE), "#1b3135")
    draw = ImageDraw.Draw(icon)
    draw.ellipse((15, 15, 240, 240), outline="#547a7a", width=4)
    draw.polygon([(79, 183), (79, 72), (180, 72), (180, 94),
                  (107, 94), (107, 118), (156, 118), (156, 140),
                  (107, 140), (107, 183)], fill="#b2f3d2")
    return icon


def default_skin(shell, trim, accent):
    texture = Image.new("RGBA", (TEXTURE_SIZE, TEXTURE_SIZE), "#151720")
    draw = ImageDraw.Draw(texture)
    draw.rounded_rectangle((2, 119, 253, 254), 16, fill=shell, outline=trim, width=2)
    draw.rectangle((0, 0, 255, 126), fill="black")
    draw.rounded_rectangle((12, 132, 243, 247), 11, outline=trim, width=2)
    draw.ellipse((228, 139, 234, 143), fill=accent)

    button, rim = "#20222d", "#12141a"
    draw.rounded_rectangle((23, 174, 94, 194), 4, fill=rim)
    draw.rounded_rectangle((42, 162, 75, 206), 4, fill=rim)
    draw.rounded_rectangle((26, 176, 91, 192), 3, fill=button)
    draw.rounded_rectangle((45, 164, 72, 204), 3, fill=button)
    for box, label in [((157, 182, 193, 204), "B"), ((194, 164, 230, 186), "A")]:
        draw.ellipse(box, fill=button, outline=rim, width=2)
        left, top, right, bottom = box
        draw.text(((left + right) // 2, (top + bottom) // 2), label, fill=accent, anchor="mm")
    for left in (97, 133):
        draw.rounded_rectangle((left, 224, left + 27, 230), 3, fill=button, outline=rim)
    return texture


def prepare_skin(path):
    with Image.open(path) as artwork:
        # Trim surplus blank space at the top. Keep the complete case at its original proportions.
        height = round(artwork.width * THEME_HEIGHT / THEME_WIDTH)
        if height > artwork.height:
            raise ValueError(f"Skin is too short for the gameplay layout: {path}")
        crop = artwork.crop((0, artwork.height - height, artwork.width, artwork.height))
        texture = crop.convert("RGBA").resize((TEXTURE_SIZE, TEXTURE_SIZE), Image.Resampling.LANCZOS)
    glass = np.asarray(texture.crop(GAME_BOX))
    if np.any(glass[:, :, :3] > 2) or np.any(glass[:, :, 3] != 255):
        raise ValueError(f"Game viewport overlaps the skin artwork: {path}")
    return texture


def build_themes(out):
    from phonekit import picture

    left, top, right, bottom = GAME_BOX
    assert all(v % 4 == 0 for v in GAME_BOX)
    lines = ["/* Generated Digamma skin textures. */", "#pragma once", "#include <stdint.h>",
             f"#define THEME_VIEW_WIDTH {THEME_WIDTH}", f"#define THEME_VIEW_HEIGHT {THEME_HEIGHT}",
             f"#define THEME_GAME_LEFT {left}", f"#define THEME_GAME_TOP {top}",
             f"#define THEME_GAME_WIDTH {right - left}", f"#define THEME_GAME_HEIGHT {bottom - top}"]
    for name, (filename, shell, trim, accent) in ASSETS.items():
        path = Path(__file__).with_name("assets") / filename
        texture = prepare_skin(path) if path.is_file() else default_skin(shell, trim, accent)
        bc7 = picture.bc7(np.asarray(texture))
        assert len(bc7) == TEXTURE_SIZE ** 2 and all(byte & 0x7f == 0x40 for byte in bc7[::16])
        lines.append(f"static const uint8_t theme_{name}[{len(bc7)}] = {{")
        lines.extend("  " + ",".join(str(byte) for byte in bc7[i:i + 32]) + "," for i in range(0, len(bc7), 32))
        lines.append("};")
        print(f"Theme {filename} packed into {len(bc7)} BC7 bytes")
    (Path(out) / "themes_gen.h").write_text("\n".join(lines) + "\n", encoding="ascii")
