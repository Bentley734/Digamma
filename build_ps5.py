"""Build Digamma against the official FruitBasket SDK."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from cores.gba import build as gba
from cores.genesis import build as genesis
from cores.nes import build as nes
from cores.snes import build as snes


ROOT = Path(__file__).resolve().parent
PLATFORM = "x86_64-sie-ps5"
APP_SOURCES = (
    "app.c", "audio.c", "emulation.c", "frame.c", "gb_core.c", "presentation.c",
    "rom_library.c", "save_file.c", "vendor/binjgb/common.c",
    "vendor/binjgb/emulator.c", "vendor/binjgb/memory.c",
)


KWRAP_FNS = ("kernel_copyin", "kernel_copyout", "kernel_proc_copyin", "kernel_proc_copyout", "kernel_getlong",
             "kernel_get_proc", "kernel_get_vmem_protection", "kernel_set_vmem_protection")   # FruitBasket sdk/kwrap.mk


def build():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("sdk", "llvm", "fruitbasket"):
        parser.add_argument(f"--{argument}", type=Path, required=True)
    paths = parser.parse_args()
    sdk, bin_dir, fruitbasket = (path.resolve() for path in
                                (paths.sdk, paths.llvm, paths.fruitbasket))
    runtime = fruitbasket / "sdk/runtime"
    imports = sdk / "target/lib"
    linker_script = sdk / "ldscripts/elf_x86_64.x"
    suffix = ".exe" if os.name == "nt" else ""
    versioned = (entry for entry in bin_dir.glob(f"clang-*{suffix}")
                 if entry.stem.removeprefix("clang-").isdecimal())
    clang = max(versioned, key=lambda entry: int(entry.stem.removeprefix("clang-")),
                default=bin_dir / f"clang{suffix}")
    linker = bin_dir / f"ld.lld{suffix}"
    for required in (clang, linker, imports / "crt1.o", linker_script, runtime / "client.c",
                     runtime / "proto.h", runtime / "install.c", fruitbasket / "sdk/tools/embed.py"):
        if not required.is_file():
            parser.error(f"Missing build dependency {required}")

    version = re.search(r'^#define FB_VERSION\s+"(\d+)\.(\d+)\.(\d+)"',
                        (runtime / "proto.h").read_text(encoding="utf-8"), flags=re.M)
    if not version or tuple(map(int, version.groups())) < (0, 2, 5):
        parser.error("Use official FruitBasket 0.2.5 or newer")

    output = ROOT / "build/ps5"
    output.mkdir(parents=True, exist_ok=True)
    environment = {**os.environ, "FRUITBASKET": str(fruitbasket), "PYTHONUTF8": "1"}

    def run(*command):
        subprocess.run([str(value) for value in command], cwd=ROOT, env=environment, check=True)

    run(sys.executable, "layout.py", output)
    flags = (
        clang, "--no-default-config", "-target", PLATFORM, "-isysroot", sdk,
        "-isystem", sdk / "target/include", "-fno-stack-protector", "-fno-plt", "-femulated-tls",
        "-fvisibility-nodllstorageclass=default", "-O2", "-std=gnu11",
        "-I", ROOT, "-I", output, "-I", runtime,
    )
    app_flags = (
        "-DPHONE_LIVE_PAGE=1", "-DPHONE_LIVE_PAD=1", "-DPHONE_LIVE_OPTIONS=1",
        "-DDIGAMMA_HAVE_GBA", "-DDIGAMMA_HAVE_NES", "-DDIGAMMA_HAVE_SNES", "-DDIGAMMA_HAVE_GENESIS",
    )
    # FruitBasket 0.2.9+: client.c calls kwrap_enable (one lock around the kernel read/write calls, sdk/kwrap.mk)
    kwrap = runtime / "kwrap.c"
    sources = [(source, ()) for source in (*APP_SOURCES, runtime / "client.c", *((kwrap,) if kwrap.exists() else ()))]
    wraps = tuple(f"--wrap={name}" for name in KWRAP_FNS) if kwrap.exists() else ()
    for core in (gba, nes, snes, genesis):
        sources.extend(core.sources())

    def compile_source(item):
        index, (source, extra) = item
        object_file = output / f"unit-{index}.o"
        run(*flags, *app_flags, *extra, "-c", source, "-o", object_file)
        return object_file

    with ThreadPoolExecutor(max_workers=min(10, os.cpu_count() or 1)) as workers:
        objects = tuple(workers.map(compile_source, enumerate(sources)))

    def link(destination, objects, libraries, wraps=()):
        response = destination.with_suffix(".rsp")
        # Keep the many object paths inside a response file for Windows.
        response.write_text("".join(f'"{item.as_posix()}"\n' for item in objects), encoding="utf-8")
        run(linker, "-m", "elf_x86_64", "-pie", "-T", linker_script, "--eh-frame-hdr",
            "-z", "max-page-size=0x4000", "-mllvm", "-emulated-tls", "--build-id=sha1",
            "--hash-style=gnu", *wraps, "-o", destination, f"@{response}", imports / "crt1.o",
            "-L", imports, *libraries, "-lc", "-lSceLibcInternal", "-lSceNet")

    executable = output / "app.elf"
    link(executable, objects, ("-lSceAudioOut", "-lSceSystemService", "-lSceUserService",
                               "-lkernel_web", "-lpthread"), wraps)
    artifact = executable.read_bytes()
    manifest_path = output / "app.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    manifest.update(size=len(artifact), sha256=hashlib.sha256(artifact).hexdigest())
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    run(sys.executable, fruitbasket / "sdk/tools/embed.py", "--installer", output / "install_gen.h",
        f"APP_ELF={executable}", f"APP_JSON={manifest_path}", f"APP_ICON={output / 'icon.bc7'}")
    installer_obj = output / "installer.o"
    run(*flags, "-c", runtime / "install.c", "-o", installer_obj)
    installer = output / "install-digamma.elf"
    link(installer, (installer_obj,), ("-lkernel_sys",))
    for path in (executable, installer):
        print(f"Built {path.name} ({path.stat().st_size:,} bytes) in {output}")


if __name__ == "__main__":
    build()
