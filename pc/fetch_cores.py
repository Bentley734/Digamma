"""Fetch optional Windows x64 libretro cores, verified against the tested DLLs.

Each core has separate terms. See the matching <core>_libretro.info under
https://github.com/libretro/libretro-core-info and each project's license.
Genesis Plus GX is listed as non-commercial.
"""

import argparse
import hashlib
import io
from pathlib import Path
from tempfile import NamedTemporaryFile
import urllib.request
import zipfile


HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parent / "build/pc/Digamma/cores" if (HERE.parent / "build_pc.py").is_file() else HERE / "cores"
BASE = "https://buildbot.libretro.com/nightly/windows/x86_64/latest/"
LIMIT = 32 * 1024 * 1024
# Windows x64, 2026-12-13. Pin the actual library, independent of ZIP timestamps.
SHA256 = {
    "sameboy": "8408553d2ca6558f1e1886523717eda57505747efa7956d0b03ea9b9db18185c",
    "mgba": "f32cce3f07e73ef47b70e55dfed57506b394ad7baa4e9e54b0dbe41d80c70b7f",
    "mesen": "be75a8d3f6cc5d267ef6709e31da473d6f1fa1c9aac8dd1b7fe522f175ba0813",
    "bsnes": "33c5a107f3140d8050e0474377f6369aa7ff31e9ef7b644c596cbcf1feb7797e",
    "genesis_plus_gx": "40dffc1c321d492fb57f770df84e769aeccf33d29f9c42ae2c78218470ada54b",
}


def fetch(name, destination, archives):
    target = destination / f"{name}_libretro.dll"
    expected = SHA256[name]
    if target.exists():
        if target.stat().st_size <= LIMIT and hashlib.sha256(target.read_bytes()).hexdigest() == expected:
            print(f"Verified {target}")
            return
        raise ValueError(f"Keep or move the existing {target} before installing this version")
    filename = target.name + ".zip"
    with ((archives / filename).open("rb") if archives else
          urllib.request.urlopen(BASE + filename, timeout=60)) as source:
        data = source.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise ValueError(f"Oversized archive: {filename}")
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        if archive.namelist() != [target.name] or archive.getinfo(target.name).file_size > LIMIT:
            raise ValueError(f"Unexpected contents in {filename}")
        dll = archive.read(target.name)
    if hashlib.sha256(dll).hexdigest() != expected:
        raise ValueError(f"{filename} has changed. Use --archives with the tested ZIPs.")
    temp = NamedTemporaryFile(dir=destination, delete=False)
    try:
        with temp:
            temp.write(dll)
        Path(temp.name).rename(target)
    finally:
        Path(temp.name).unlink(missing_ok=True)
    print(f"Installed {target}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dest", type=Path, default=OUTPUT, help="Digamma cores directory")
    parser.add_argument("--archives", type=Path, help="use a local folder of ZIPs instead of downloading")
    args = parser.parse_args()
    args.dest.mkdir(parents=True, exist_ok=True)
    for name in SHA256:
        try:
            fetch(name, args.dest, args.archives)
        except (OSError, ValueError, zipfile.BadZipFile) as error:
            raise SystemExit(f"{name}: {error}") from error


if __name__ == "__main__":
    main()
