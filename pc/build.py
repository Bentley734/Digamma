"""Build the shared native phone player, desktop preview and VODKA adapter."""

from pathlib import Path
import os
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from PIL import Image

from build_pc import ROOT, OUTPUT, run
from theme_art import PHONE_ICON

DATA = OUTPUT / "Digamma"
PHONE = (864, 1536)
# Match enum game_skin in ui.h. Plain has no image and keeps its original ID.
SKINS = ("pocket-black", "atomic-pink", None, "pikachu", "bulbasaur", "charmander",
         "squirtle", "rayquaza-sp")
BUNDLED = ROOT / "pc/skins"
DISPLAY_HEIGHT = 778
SP_LCD = (102, 108, 762, 548)  # Half-open pixel bounds on the native phone display.


def skin_art(name):
    """Resample the source once. Embed only the rows that contain artwork."""
    # Preserve the original PS5 source filename for the pink shell.
    filename = "atomic-purple" if name == "atomic-pink" else name
    with Image.open(ROOT / "assets" / (filename + ".png")) as source:
        image = source.convert("RGB")
    if name == "rayquaza-sp":
        # The complete clamshell extends above the usual bottom-aligned crop.
        # Remove only the black margins and fit the whole shell to the phone.
        if image.size != (1320, 2868) or image.getbbox() != (0, 237, 1320, 2771):
            raise ValueError(f"Check the SP display alignment for {name}")
        shell = image.crop(image.getbbox()).resize((800, PHONE[1]), Image.Resampling.LANCZOS)
        skin = Image.new("RGB", PHONE)
        skin.paste(shell, ((PHONE[0] - shell.width) // 2, 0))
        # The original includes a faint LCD outline. Leave it outside the video.
        if max(high for _, high in skin.crop(SP_LCD).getextrema()) > 12:
            raise ValueError(f"Artwork overlaps the SP display: {name}")
        skin.paste("black", SP_LCD)
        return skin

    # Same bottom-aligned glass crop as theme_art.py.
    h = round(image.width * PHONE[1] / PHONE[0])
    if h > image.height or image.width < PHONE[0]:
        raise ValueError(f"Skin too small: {name}")
    image = image.crop((0, image.height - h, image.width, image.height))
    skin = image.resize(PHONE, Image.Resampling.LANCZOS)
    if skin.crop((0, 0, PHONE[0], DISPLAY_HEIGHT)).getbbox():
        raise ValueError(f"Artwork overlaps the gameplay viewport: {name}")
    return skin.crop((0, DISPLAY_HEIGHT, *PHONE))


def resources(builder):
    assets = OUTPUT / "assets"
    assets.mkdir(exist_ok=True)
    # The PC phone and PS5 launcher both use the full 256-pixel tile.
    with Image.open(PHONE_ICON) as icon:
        icon = icon.convert("RGBA")
        sizes = [(side, side) for side in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)]
        icon.save(assets / "app.ico", sizes=sizes)
        (assets / "icon.rgba").write_bytes(icon.resize((256, 256), Image.Resampling.LANCZOS).tobytes())

    def resource(name, entries):
        rc = assets / (name + ".rc")
        obj = assets / (name + ".o")
        rc.write_text("".join(f'{key} "{(assets / file).as_posix()}"\n' for key, file in entries))
        run(builder.bin / "llvm-windres.exe", "-i", rc, "-o", obj, "-O", "coff")
        return obj

    skins = []
    for i, name in enumerate(SKINS):
        if name is None:
            continue
        art = skin_art(name).convert("RGBA")
        (assets / (name + ".bgra")).write_bytes(art.tobytes("raw", "BGRA"))
        skins.append((f"{10 + i} RCDATA", name + ".bgra"))
    return resource("art", skins), resource("icon", [("1 ICON", "app.ico")])


def player(builder, test=False):
    DATA.mkdir(exist_ok=True)
    for folder in ("cores", "system", "saves", "skins", "roms/GB", "roms/GBC", "roms/GBA",
                   "roms/NES", "roms/SNES", "roms/Genesis"):
        (DATA / folder).mkdir(parents=True, exist_ok=True)
    art, icon = resources(builder)
    flags = ("-Wall", "-Wextra", "-Werror")
    parts = [builder.compile(f"pc/{source}.c", flags)
             for source in ("view", "retro", "sound", "skins", "skin_png", "states")]
    parts.extend([art, builder.cores()])
    libs = ["-lgdi32", "-lwinmm", "-lxinput1_4", "-lole32", "-lwindowscodecs", "-lbcrypt"]
    if test:
        out = OUTPUT / "tests"
        if os.environ.get("DIGAMMA_TEST_SDL"):
            bridge = builder.link(out / "quiet_pad_test.dll",
                                  [builder.compile("pc/vodka/quiet_pad_test.c", flags)], ["-shared"])
            run(sys.executable, "-I", "-B", ROOT / "pc/vodka/test_quiet_pad.py", bridge)
        with TemporaryDirectory(dir=out) as scratch:
            tmp = Path(scratch)
            shutil.copytree(out / "roms", tmp / "roms")
            shutil.copytree(DATA / "cores", tmp / "cores")
            shutil.copytree(BUNDLED, tmp / "incoming")
            shutil.copyfile(ROOT / "assets/rayquaza-sp.png", tmp / "incoming/Surprise.PNG")
            exe = builder.link(tmp / "player_test.exe", [builder.compile("pc/player_test.c"), *parts], libs)
            subprocess.run([exe, out], cwd=ROOT, check=True, timeout=60)
        styles = ("iphone", "iphone-dark", "glass", "glass-dark",
                  "golden-hour", "vice-pink", "golden-hour-dark", "vice-pink-dark")
        menus = [f"{style}-{screen}" for style in styles
                 for screen in ("home", "settings", "shelf", "resume", "pause", "empty", "skins")]
        panels = [name for name in SKINS if name]
        pickers = [f"picker-{name}" for name in SKINS[3:]]
        drops = [f"custom-{i}" for i in range(9)] + [
            "custom-sp", "picker-custom", "picker-pink", "picker-purple", "picker-yellow"]
        for name in (*menus, *panels, *pickers, *drops, "sp-gb", "home", "library", "settings", "help",
                     "resume", "shelf", "empty", "cores", "purple", "pad-help", "notice", "theme-preview",
                     "pad-locked", "pad-unlocked", "pad-sticks", "gta-sticks", "game-tools"):
            frame = (out / (name + ".bgra")).read_bytes()
            if name in ("rayquaza-sp", "sp-gb"):
                artwork = (OUTPUT / "assets/rayquaza-sp.bgra").read_bytes()
                outside = Image.frombytes("RGBA", PHONE, frame, "raw", "BGRA")
                outside.paste("black", SP_LCD)
                if outside.tobytes("raw", "BGRA") != artwork:
                    raise ValueError(f"Frame spills outside the SP display: {name}")
            elif name in panels:
                artwork = (OUTPUT / "assets" / (name + ".bgra")).read_bytes()
                start = DISPLAY_HEIGHT * PHONE[0] * 4
                if frame[start:] != artwork:
                    raise ValueError(f"Bezel differs from native-resolution artwork: {name}")
            Image.frombytes("RGB", PHONE, frame, "raw", "BGRX").save(out / (name + ".png"))
        mod = OUTPUT / "Digamma.dll"
        if mod.is_file():
            smoke = builder.link(out / "vodka-smoke.exe", [builder.compile("pc/vodka/smoke.c", flags)],
                                 ["-ld3d12", "-ldxguid", "-lxinput1_4"])
            subprocess.run([smoke, mod], cwd=ROOT, check=True, timeout=30)
        return
    imports = OUTPUT / "libplayer.a"
    builder.link(DATA / "Player.dll", [builder.compile("pc/player.c", flags), *parts],
                 ["-shared", f"-Wl,--out-implib,{imports}", *libs])
    builder.link(DATA / "Digamma.exe", [builder.compile("pc/desktop.c", flags), icon, imports],
                 ["-mwindows", "-lgdi32", "-lwinmm"])
    shutil.copyfile(ROOT / "LICENSE", DATA / "LICENSE")
    for png in BUNDLED.glob("*.png"):
        dest = DATA / "skins" / png.name
        if not dest.exists():
            shutil.copyfile(png, dest)
    for name in ("README.md", "NOTICE.txt"):
        if (ROOT / "pc" / name).exists():
            shutil.copyfile(ROOT / "pc" / name, DATA / name)
    print(f"Built desktop player in {DATA}")


def build(builder):
    from pc.vodka.build import vodka
    player(builder)
    vodka()
