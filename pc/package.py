"""Package a staged, tested PC build for release. Requires Python 3.11+."""

import hashlib
import io
import os
from pathlib import Path, PurePosixPath
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
import tomllib
import zipfile


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from pc.vodka.build import BASE, REV


NAME = "Digamma-PC-v0.5.0"
BUILD = ROOT / "build/pc"
RELEASE = ROOT / "build/release"
APP = "mods/Digamma/"
RENDERER = f"larp-phone-mod-{REV}"
NOTICES = (
    "vendor/binjgb/LICENSE", "vendor/binjgb/SOURCE.txt",
    "cores/gba/UPSTREAM.md", "cores/gba/mgba-0.10.5/LICENSE",
    "cores/gba/mgba-0.10.5/res/licenses/blip_buf.txt",
    "cores/gba/mgba-0.10.5/res/licenses/inih.txt",
    "cores/nes/UPSTREAM.md", "cores/nes/upstream/Copying", "cores/nes/upstream/Authors",
    "cores/snes/UPSTREAM.md", "cores/snes/upstream/LICENSE.txt",
    "cores/genesis/UPSTREAM.md", "cores/genesis/vendor/LICENCE.txt",
    "cores/genesis/vendor/libraries/clown68000/LICENCE.txt",
    "cores/genesis/vendor/libraries/clownz80/LICENCE.txt",
    "cores/genesis/vendor/libraries/clowncommon/licence.txt",
)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def git_archive(repo, revision):
    return subprocess.check_output(["git", "-C", repo, "-c", "core.autocrlf=false",
                                    "archive", "--format=zip", revision])


def indexed_source():
    # Archive the index, including newly staged PC files, without creating a commit.
    subprocess.run(["git", "diff", "--quiet"], cwd=ROOT, check=True)
    tree = subprocess.check_output(["git", "write-tree"], cwd=ROOT, text=True).strip()
    files = {}
    with zipfile.ZipFile(io.BytesIO(git_archive(ROOT, tree))) as archive:
        for entry in archive.infolist():
            if entry.is_dir():
                continue
            path = PurePosixPath(entry.filename)
            if (set(path.parts) & {"build", "target", "roms", "saves", "__pycache__"} or
                    path.suffix.lower() in {".dll", ".exe", ".pdb", ".sav", ".srm", ".gb", ".gbc",
                                            ".gba", ".sfc", ".smc", ".nes", ".bin", ".gen", ".rpf"}):
                raise ValueError(f"Unexpected file in source tree: {path}")
            files[entry.filename] = archive.read(entry)
    for name in ("build_pc.py", "icon.png", "theme_art.py", "pc/package.py", "pc/vodka/phone.patch", "pc/vodka/player.rs"):
        if name not in files:
            raise ValueError(f"Stage {name} before packaging")
    return files


def runtime(source):
    # Never recurse through the output directory. It may contain a user's saves,
    # firmware, downloaded cores and library alongside the freshly built files.
    files = {}
    for name in ("Digamma.dll", "Digamma/Digamma.exe", "Digamma/Player.dll"):
        data = (BUILD / name).read_bytes()
        for path in (str(ROOT), ROOT.as_posix(), str(Path.home()), Path.home().as_posix()):
            if path.encode() in data or path.encode("utf-16le") in data:
                raise ValueError(f"Local build path in {name}. Rebuild with path remapping.")
        files["mods/" + name] = data
    for name in ("LICENSE", "NOTICE.txt", "README.md"):
        data = (BUILD / "Digamma" / name).read_bytes()
        original = source[name if name == "LICENSE" else "pc/" + name]
        if data.replace(b"\r\n", b"\n") != original.replace(b"\r\n", b"\n"):
            raise ValueError(f"Rebuild before packaging the updated {name}")
        files[APP + name] = data
    files[APP + "fetch_cores.py"] = source["pc/fetch_cores.py"]
    # User replacements can share a bundled skin's filename. Ship the indexed artwork.
    bundled = PurePosixPath("pc/skins")
    skins = [p for p in map(PurePosixPath, source) if p.parent == bundled and p.suffix.lower() == ".png"]
    if len(skins) != 9:
        raise ValueError("Stage all nine bundled PNGs in pc/skins before packaging")
    for skin in skins:
        files[APP + "skins/" + skin.name] = source[skin.as_posix()]
    for name in ("cores", "saves", "system", "roms/GB", "roms/GBC", "roms/GBA",
                 "roms/NES", "roms/SNES", "roms/Genesis"):
        files[APP + name + "/"] = b""
    for name in NOTICES:
        files[APP + "licenses/" + name] = source[name]
    return files


def renderer(source, files):
    # Include the original renderer alongside the tracked adaptation patch.
    upstream = git_archive(BASE, REV)
    source[f"vendor/{RENDERER}.zip"] = upstream
    with zipfile.ZipFile(io.BytesIO(upstream)) as archive:
        if REV.encode() not in files[APP + "NOTICE.txt"]:
            raise ValueError("Update NOTICE.txt to identify the pinned renderer")
        files[APP + "licenses/larp-phone-mod/LICENSE"] = archive.read("LICENSE")
        lock = tomllib.loads(archive.read("Cargo.lock").decode())

    # Only include the exact published source crates in the renderer lockfile.
    # Neither Cargo's working tree nor its private configuration is copied.
    homes = [ROOT / "build/cargo", Path(os.getenv("CARGO_HOME", Path.home() / ".cargo"))]
    for package in lock["package"]:
        if "source" not in package:
            continue
        key = f"{package['name']}-{package['version']}"
        cache = (path for home in homes for path in (home / "registry/cache").glob(f"*/{key}.crate"))
        path = next(cache, None)
        if not path or sha256(data := path.read_bytes()) != package["checksum"]:
            raise ValueError(f"Missing or mismatched Cargo archive for {key}")
        source[f"vendor/phone-crates/{key}.crate"] = data
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as crate:
            found = False
            for member in crate:
                name = PurePosixPath(member.name)
                if (member.isfile() and name.parent == PurePosixPath(key) and
                        name.name.lower().startswith(("license", "licence", "notice", "copying"))):
                    files[APP + "licenses/rust/" + member.name] = crate.extractfile(member).read()
                    found = True
            if not found:
                raise ValueError(f"Review license files for {key}")


def write_zip(target, entries, prefix=""):
    # A fixed timestamp and entry order make repeat runs byte-identical.
    with zipfile.ZipFile(target, "w") as archive:
        for name, data in sorted(entries.items()):
            entry = zipfile.ZipInfo(prefix + name)
            entry.create_system = 3
            entry.external_attr = (0o40755 << 16) | 0x10 if name.endswith("/") else 0o100644 << 16
            archive.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED)
    return f"{sha256(target.read_bytes())}  {target.name}\n"


def main():
    source = indexed_source()
    files = runtime(source)
    renderer(source, files)
    RELEASE.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=RELEASE) as scratch:
        output = Path(scratch)
        checksums = write_zip(output / f"{NAME}-win64.zip", files)
        checksums += write_zip(output / f"{NAME}-source.zip", source, NAME + "/")
        (output / "SHA256SUMS.txt").write_text(checksums, encoding="ascii", newline="\n")
        for item in output.iterdir():
            item.replace(RELEASE / item.name)
    print(checksums, end="")


if __name__ == "__main__":
    main()
