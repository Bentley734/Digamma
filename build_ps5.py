"""Build Digamma for upstream FruitBasket, compat17 and compat17 HD in one package."""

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
    "app.c", "ps5_runtime.c", "ps5_states.c", "ps5_skins.c", "audio.c", "emulation.c", "frame.c", "gb_core.c", "presentation.c",
    "rom_library.c", "save_file.c", "vendor/binjgb/common.c",
    "vendor/binjgb/emulator.c", "vendor/binjgb/memory.c",
)


def build():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("sdk", "llvm", "fruitbasket"):
        parser.add_argument(f"--{argument}", type=Path, required=True)
    paths = parser.parse_args()
    sdk, bin_dir, fruitbasket = (path.resolve() for path in
                                (paths.sdk, paths.llvm, paths.fruitbasket))
    runtime = fruitbasket / "sdk/runtime"
    classic = ROOT / "vendor/fruitbasket_compat17"
    legacy_runtime = classic / "sdk/runtime"
    imports = sdk / "target/lib"
    linker_script = sdk / "ldscripts/elf_x86_64.x"
    suffix = ".exe" if os.name == "nt" else ""
    versioned = (entry for entry in bin_dir.glob(f"clang-*{suffix}")
                 if entry.stem.removeprefix("clang-").isdecimal())
    clang = max(versioned, key=lambda entry: int(entry.stem.removeprefix("clang-")),
                default=bin_dir / f"clang{suffix}")
    linker = bin_dir / f"ld.lld{suffix}"
    for required in (clang, linker, imports / "crt1.o", linker_script, runtime / "client.c",
                     runtime / "proto.h", runtime / "install.c", legacy_runtime / "client.c",
                     legacy_runtime / "phone.h", fruitbasket / "sdk/tools/embed.py"):
        if not required.is_file():
            parser.error(f"Missing build dependency {required}")

    version = re.search(r'^#define FB_VERSION\s+"(\d+)\.(\d+)\.(\d+)"',
                        (runtime / "proto.h").read_text(encoding="utf-8"), flags=re.M)
    if not version or tuple(map(int, version.groups())) < (0, 2, 9):
        parser.error("Build with the official FruitBasket 0.2.9 SDK or newer")

    output = ROOT / "build/ps5"
    output.mkdir(parents=True, exist_ok=True)
    environment = {**os.environ, "FRUITBASKET": str(fruitbasket), "PYTHONUTF8": "1"}

    def run(*command):
        subprocess.run([str(value) for value in command], cwd=ROOT, env=environment, check=True)

    run(sys.executable, "layout.py", output)
    compat = output / "compat"
    compat_hd = output / "compat_hd"
    compat_hdw = output / "compat_hd_wallpaper"

    def compat_layout(destination, hd=False, wallpaper=False):
        destination.mkdir(exist_ok=True)
        args = [sys.executable, "compat_layout.py", str(destination)]
        if hd:
            args.append("--hd")
        if wallpaper:
            args.append("--wallpaper")
        subprocess.run(args, cwd=ROOT, env={**environment, "FRUITBASKET": str(classic)}, check=True)
        generated = (destination / "app_gen.h").read_text(encoding="utf-8")
        pictures = (destination / "pictures.h").read_text(encoding="utf-8")
        expected = 11 if wallpaper else 10 if hd else 5
        if wallpaper and not re.search(r"^#define PIC_WALLPAPER\s+10\b", generated, re.M):
            parser.error("The HD wallpaper must follow the nine shell tiles")
        if (not re.search(r"^#define PIC_DISPLAY\s+0\b", generated, re.M) or
                not re.search(rf"^#define APP_NPICS\s+{expected}\b", pictures, re.M)):
            parser.error(f"Unexpected picture registration in {destination}")
        return re.findall(r"\bEV_DIGAMMA_\w+\b", generated)

    # Button IDs follow layout order. Translate by generated event name,
    # keeping page notifications and the adjustable-row flag intact.
    events = compat_layout(compat)
    if (compat_layout(compat_hd, hd=True) != events or
            compat_layout(compat_hdw, hd=True, wallpaper=True) != events):
        parser.error("All compat17 layouts must use the same event IDs")
    if len(set(events)) != len(events) or not 1 <= len(events) <= 32:
        parser.error("Unexpected compat17 event table")
    (compat / "actions.h").write_text(
        "static const int compat_actions[] = { " + ", ".join(events) + " };\n", encoding="ascii")
    classic_api = (legacy_runtime / "phone.h").read_text(encoding="utf-8")
    rename = sorted(set(re.findall(r"\bphone_(\w+)\s*\(", classic_api)))

    # Build the three compat17 clients with separate picture tables and SDK
    # globals. All deliver the same event IDs to Digamma's compact UI.
    def compat_client(prefix, layout):
        options = (
            "-I", layout, "-I", legacy_runtime,
            f"-Dmain=digamma_{prefix}_main", "-Dapp_event=classic_event",
            "-DFB_CLIENT_FAST_TICK=1", "-DFB_DIGAMMA_FRAME_ICON=1", "-DFB_DIGAMMA_SMOOTH=1",
            "-DFB_DIGAMMA_DEADLINE=1", "-DFB_DIGAMMA_SKIN_FALLBACK=1",
            *(f"-Dphone_{fn}={prefix}_{fn}" for fn in rename),
        )
        if prefix in ("hd", "hdw"):
            options += ("-DFB_DIGAMMA_HD=1",)
        return legacy_runtime / "client.c", options

    flags = (
        clang, "--no-default-config", "-target", PLATFORM, "-isysroot", sdk,
        "-isystem", sdk / "target/include", "-fno-stack-protector", "-fno-plt", "-femulated-tls",
        "-fvisibility-nodllstorageclass=default", "-O2", "-std=gnu11",
        "-I", ROOT,
    )
    headers = ("-I", output, "-I", runtime)
    app_flags = (
        "-DDIGAMMA_DUAL",
        "-DPHONE_LIVE_PAGE=1", "-DPHONE_LIVE_PAD=1", "-DPHONE_LIVE_OPTIONS=1",
        "-DDIGAMMA_HAVE_GBA", "-DDIGAMMA_HAVE_NES", "-DDIGAMMA_HAVE_SNES", "-DDIGAMMA_HAVE_GENESIS",
    )
    sources = [(source, ()) for source in APP_SOURCES]
    sources.append((runtime / "client.c", ("-Dmain=digamma_modern_main",)))
    sources.append(compat_client("classic", compat))
    sources.append(compat_client("hd", compat_hd))
    sources.append(compat_client("hdw", compat_hdw))
    # Follow the app SDK's link options when using a release that ships kwrap.mk.
    sdk_ldflags = []
    app_rules = fruitbasket / "sdk/kwrap.mk"
    if app_rules.is_file():
        rules = app_rules.read_text(encoding="utf-8").replace("\\\n", " ")
        names = re.search(r"^FB_KWRAP_FNS\s*:=\s*(.+)$", rules, re.M)
        if not names or not re.fullmatch(r"[\w \t]+", names[1]):
            parser.error("Unrecognized FruitBasket app link rules")
        sdk_ldflags = ["--wrap=" + name for name in names[1].split()]
        sources.append((runtime / "kwrap.c", ()))
    for core in (gba, nes, snes, genesis):
        sources.extend(core.sources())

    def compile_source(item):
        index, (source, extra) = item
        object_file = output / f"unit-{index}.o"
        includes = () if source == legacy_runtime / "client.c" else headers
        run(*flags, *includes, *app_flags, *extra, "-c", source, "-o", object_file)
        return object_file

    with ThreadPoolExecutor(max_workers=min(10, os.cpu_count() or 1)) as workers:
        objects = tuple(workers.map(compile_source, enumerate(sources)))

    def link(destination, objects, libraries):
        response = destination.with_suffix(".rsp")
        # Keep the many object paths inside a response file for Windows.
        response.write_text("".join(f'"{item.as_posix()}"\n' for item in objects), encoding="utf-8")
        run(linker, "-m", "elf_x86_64", "-pie", "-T", linker_script, "--eh-frame-hdr",
            "-z", "max-page-size=0x4000", "-mllvm", "-emulated-tls", "--build-id=sha1",
            "--hash-style=gnu", "-o", destination, f"@{response}", imports / "crt1.o",
            "-L", imports, *libraries, "-lc", "-lSceLibcInternal", "-lSceNet")

    executable = output / "app.elf"
    link(executable, objects, (*sdk_ldflags, "-lSceAudioOut", "-lSceSystemService", "-lSceUserService",
                               "-lkernel_web", "-lpthread"))
    artifact = executable.read_bytes()
    manifest_path = output / "app.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    # Only the upstream layout requires extended slots. The compat17
    # layout and client are selected before any registration with the host.
    for requirement in manifest["requires"]:
        if requirement["name"].startswith("FruitBasket "):
            requirement["name"] = "FruitBasket 0.2.9 recommended (0.2.5+ or compat17)"
    manifest.update(size=len(artifact), sha256=hashlib.sha256(artifact).hexdigest())
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    run(sys.executable, fruitbasket / "sdk/tools/embed.py", "--installer", output / "install_gen.h",
        f"APP_ELF={executable}", f"APP_JSON={manifest_path}", f"APP_ICON={output / 'icon.bc7'}")
    installer_obj = output / "installer.o"
    run(*flags, *headers, "-c", runtime / "install.c", "-o", installer_obj)
    installer = output / "install-digamma.elf"
    link(installer, (installer_obj,), ("-lkernel_sys",))
    for path in (executable, installer):
        print(f"Built {path.name} ({path.stat().st_size:,} bytes) in {output}")


if __name__ == "__main__":
    build()
