"""Build Digamma for Windows x64 with Python 3, Pillow and LLVM-MinGW (UCRT)."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from cores.gba import build as gba
from cores.genesis import build as genesis
from cores.nes import build as nes
from cores.snes import build as snes


ROOT = Path(__file__).resolve().parent
OUTPUT = ROOT / "build/pc"
DRIVER = "x86_64-w64-mingw32-clang.exe"
COMMON = (
    "emulation.c", "frame.c", "gb_core.c", "rom_library.c", "save_file.c",
    "vendor/binjgb/common.c", "vendor/binjgb/emulator.c", "vendor/binjgb/memory.c",
)
FLAGS = (
    "-std=gnu11", "-O2", "-I.", "-ffunction-sections", "-fdata-sections",
    "-DDIGAMMA_HAVE_GBA", "-DDIGAMMA_HAVE_NES", "-DDIGAMMA_HAVE_SNES", "-DDIGAMMA_HAVE_GENESIS",
)


def run(*command):
    subprocess.run(command, cwd=ROOT, check=True)


def current(obj, deps):
    """All project headers, including unity builds, are tracked by Clang."""
    try:
        stamp = obj.stat().st_mtime_ns
        # -MT obj fixes the target spelling. Source names are relative to ROOT.
        lines = deps.read_text(encoding="utf-8").replace("\\\n", " ")
        inputs = lines.removeprefix("obj:").replace("\\ ", "\0").split()
        return inputs and all((ROOT / item.replace("\0", " ")).stat().st_mtime_ns <= stamp
                              for item in inputs)
    except FileNotFoundError:
        return False


class PCBuild:
    def __init__(self, llvm=None):
        if llvm is None:
            llvm = ROOT / "build/toolchain"
            if not llvm.exists() and (driver := shutil.which(DRIVER)):
                llvm = Path(driver).parent
        self.bin = Path(llvm).resolve()
        if (self.bin / "bin").is_dir():
            self.bin /= "bin"
        self.cc = self.bin / DRIVER
        if not self.cc.is_file():
            raise SystemExit(f"Missing {self.cc}. Set --llvm to your LLVM-MinGW UCRT directory.")
        self.version = subprocess.check_output([self.cc, "--version"])
        self.objects = OUTPUT / "obj"
        self.objects.mkdir(parents=True, exist_ok=True)
        self.library = None

    def compile(self, source, flags=()):
        source = (ROOT / source).relative_to(ROOT).as_posix()
        args = [*FLAGS, *map(str, flags), "-c", source]
        key = hashlib.sha256(self.version + "\0".join(args).encode()).hexdigest()[:16]
        obj = self.objects / f"{Path(source).stem}-{key}.o"
        deps = obj.with_suffix(".d")
        if not current(obj, deps):
            run(self.cc, *args, "-MMD", "-MT", "obj", "-MF", deps, "-o", obj)
        return obj

    def cores(self):
        if self.library:
            return self.library
        sources = [(path, ()) for path in COMMON]
        for module in (gba, nes, snes, genesis):
            sources.extend(module.sources())
        with ThreadPoolExecutor(max_workers=min(10, os.cpu_count() or 1)) as workers:
            objects = list(workers.map(lambda item: self.compile(*item), sources))

        # Over 600 object paths exceed the Windows command line limit.
        archive = OUTPUT / "libdigamma.a"
        response = OUTPUT / "cores.rsp"
        members = "".join(f'"{obj.relative_to(ROOT).as_posix()}"\n' for obj in objects)
        if (not archive.exists() or not response.exists() or response.read_text() != members
                or max(obj.stat().st_mtime_ns for obj in objects) > archive.stat().st_mtime_ns):
            response.write_text(members, encoding="utf-8")
            # Recreate the archive so removed and renamed objects cannot linger.
            archive.unlink(missing_ok=True)
            run(self.bin / "llvm-ar.exe", "rcs", archive, f"@{response}")
        self.library = archive
        return archive

    def link(self, output, objects, flags=()):
        output = ROOT / output
        output.parent.mkdir(parents=True, exist_ok=True)
        run(self.cc, "-static", "-Wl,--gc-sections", "-o", output, *objects, *flags,
            "-lshlwapi", "-lshell32")
        return output


def test(builder):
    """Create six original cartridges and exercise the same library as the PC app."""
    from cores.genesis.test import demo as genesis_demo
    from cores.nes.test import demo as nes_demo

    library = builder.cores()
    out = OUTPUT / "tests"
    roms = out / "roms"

    def fixture(system, ext):
        directory = roms / system
        directory.mkdir(parents=True, exist_ok=True)
        return directory / f"Digamma-{system}-demo.{ext}"

    def executable(name, source):
        return builder.link(out / f"{name}.exe", [builder.compile(source), library])

    gb, gbc = fixture("GB", "gb"), fixture("GBC", "gbc")
    run(sys.executable, "tests/make_demo_rom.py", gb, "--gb", "--battery")
    run(sys.executable, "tests/make_demo_rom.py", gbc)
    with TemporaryDirectory(dir=out) as scratch:
        invalid = Path(scratch) / "invalid.gb"
        invalid.write_bytes(b"")
        run(executable("gb", "tests/gb_core_test.c"), gb, gbc, Path(scratch) / "test.sav", invalid)

    gba = fixture("GBA", "gba")
    obj, elf = out / "test_guest.o", out / "test_guest.elf"
    run(builder.bin / "clang.exe", "--target=armv4t-none-eabi", "-c", "cores/gba/test_guest.s", "-o", obj)
    run(builder.bin / "ld.lld.exe", "-Ttext=0x08000000", "-e", "_start", obj, "-o", elf)
    run(builder.bin / "llvm-objcopy.exe", "-O", "binary", "-j", ".text", elf, gba)
    run(executable("gba", "cores/gba/test_core.c"), gba)

    nes = fixture("NES", "nes")
    nes.write_bytes(nes_demo())
    run(executable("nes", "cores/nes/test.c"), nes)
    snes = executable("snes", "cores/snes/tests/snes_test.c")
    run(snes, "--write-rom", fixture("SNES", "sfc"))
    run(snes)
    genesis = fixture("Genesis", "md")
    genesis.write_bytes(genesis_demo(audio=True))
    run(executable("genesis", "cores/genesis/test.c"), genesis)
    run(executable("controls", "tests/controls_input_test.c"))
    run(builder.link(out / "sound.exe", [builder.compile("pc/sound_test.c")], ["-lwinmm"]))
    # Start the combined test with clean save data on every run.
    with TemporaryDirectory(dir=out) as saves:
        run(executable("multisystem", "tests/multisystem_test.c"), roms, saves)
    retro = builder.link(out / "retro.exe", [
        builder.compile("pc/retro_test.c"), builder.compile("pc/retro.c"),
        builder.compile("pc/states.c"), library,
    ], ["-lbcrypt"])
    # bsnes writes its own saves under the frontend's SAVE_DIRECTORY on unload.
    # Keep tests isolated from real saves and any custom firmware in the app.
    with TemporaryDirectory(dir=out) as scratch:
        data = Path(scratch)
        for folder in ("cores", "saves", "system"):
            (data / folder).mkdir()
        for dll in (OUTPUT / "Digamma/cores").glob("*_libretro.dll"):
            shutil.copyfile(dll, data / "cores" / dll.name)
        subprocess.run([retro, data, roms], cwd=ROOT, check=True, timeout=60)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--llvm", type=Path, help="LLVM-MinGW installation or bin directory")
    targets = parser.add_mutually_exclusive_group()
    targets.add_argument("--desktop", action="store_true", help="build the desktop player without VODKA")
    targets.add_argument("--test", action="store_true", help="test the cores, audio and player with homebrew")
    options = parser.parse_args()
    from pc.build import build, player
    builder = PCBuild(options.llvm)
    if options.test:
        test(builder)
        player(builder, test=True)
        print("All enabled Digamma PC tests passed.")
    elif options.desktop:
        player(builder)
    else:
        build(builder)


if __name__ == "__main__":
    main()
