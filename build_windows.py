"""Build a PS5 FruitBasket app using the portable LLVM and payload SDK."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from importlib import import_module
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
SOURCES = [
    "app.c", "rom_library.c", "frame.c", "emulation.c", "save_file.c", "gb_core.c",
    "vendor/binjgb/common.c", "vendor/binjgb/emulator.c", "vendor/binjgb/memory.c",
]
SYSTEMS = {"gba": "GBA", "nes": "NES", "snes": "SNES", "genesis": "Genesis"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--llvm", type=Path, required=True)
    parser.add_argument("--fruitbasket", type=Path, required=True)
    parser.add_argument("--systems", nargs="*", choices=SYSTEMS, default=list(SYSTEMS),
                        help="Additional cores to build (default: all)")
    args = parser.parse_args()
    sdk, llvm, fruitbasket = (p.resolve() for p in (args.sdk, args.llvm, args.fruitbasket))
    drivers = sorted(llvm.glob("clang-*.exe"))
    driver = next((p for p in reversed(drivers) if p.stem.removeprefix("clang-").isdigit()), llvm / "clang.exe")
    runtime = fruitbasket / "sdk/runtime"
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    tool_env = {**os.environ, "FRUITBASKET": str(fruitbasket), "PYTHONUTF8": "1"}
    active_systems = dict.fromkeys(args.systems)
    tool_env["DIGAMMA_DESCRIPTION"] = ", ".join(["GB", "GBC", *(SYSTEMS[s] for s in active_systems)]) + " on your phone"

    def run(cmd):
        subprocess.run([str(arg) for arg in cmd], cwd=ROOT, env=tool_env, check=True)

    run([sys.executable, "layout.py", build])
    flags = [
        driver, "--no-default-config", "-target", "x86_64-sie-ps5", "-isysroot", sdk,
        "-isystem", sdk / "target/include", "-fno-stack-protector", "-fno-plt", "-femulated-tls",
        "-fvisibility-nodllstorageclass=default", "-O2", "-std=gnu11", "-I", runtime, "-I", build, "-I", ROOT,
        "-DFB_CLIENT_FAST_TICK=1", "-DFB_DIGAMMA_FRAME_ICON=1", "-DFB_DIGAMMA_SMOOTH=1",
        "-DFB_DIGAMMA_DEADLINE=1",
        *(f"-DDIGAMMA_HAVE_{s.upper()}" for s in active_systems),
    ]
    sources = [(name, []) for name in [*SOURCES, runtime / "client.c"]]
    for system in active_systems:
        sources.extend(import_module(f"cores.{system}.build").sources())

    def compile_source(item):
        index, (name, extra_flags) = item
        obj = f"build/unit-{index}.o"
        run([*flags, *extra_flags, "-c", name, "-o", obj])
        return obj

    with ThreadPoolExecutor(max_workers=min(10, os.cpu_count() or 1)) as pool:
        objects = list(pool.map(compile_source, enumerate(sources)))

    executable = build / "app.elf"
    response = build / "objects.rsp"
    response.write_text("\n".join(objects) + "\n", encoding="ascii")
    run([
        llvm / "ld.lld.exe", "-m", "elf_x86_64", "-pie", "-T", sdk / "ldscripts/elf_x86_64.x",
        "--eh-frame-hdr", "-z", "max-page-size=0x4000", "-mllvm", "-emulated-tls", "--build-id=sha1",
        "--hash-style=gnu", "-o", executable, f"@{response}", sdk / "target/lib/crt1.o", "-L", sdk / "target/lib",
        "-L", sdk / "target/user/homebrew/lib", "-lSceSystemService", "-lSceUserService",
        "-lkernel_web", "-lc", "-lSceLibcInternal", "-lSceNet",
    ])
    artifact = executable.read_bytes()
    config = build / "app.json"
    metadata = json.loads(config.read_text(encoding="utf-8"))
    metadata.update(size=len(artifact), sha256=hashlib.sha256(artifact).hexdigest())
    config.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    print(f"Built {executable} ({len(artifact):,} bytes)")


if __name__ == "__main__":
    main()
