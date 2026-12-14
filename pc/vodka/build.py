"""Build Digamma.dll against a pinned, source-only copy of the GPL phone renderer."""

import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

from build_pc import ROOT, OUTPUT, run

BASE = ROOT / "build/phone-base"
ADAPTER = ROOT / "pc/vodka"
CRATE = OUTPUT / "phone"
REV = "4406d43eea249800cb8f4a37fd61f701cab47ef3"
URL = "https://github.com/aaddrruuss/larp-phone-mod.git"


def prepare():
    # Extract only tracked sources from the exact revision. No web or TV browser.
    bundled = ROOT / "vendor" / f"larp-phone-mod-{REV}.zip"
    if bundled.is_file():
        source = bundled.read_bytes()
    else:
        if not BASE.is_dir():
            run("git", "clone", "--no-checkout", URL, BASE)
        source = subprocess.check_output(["git", "-C", BASE, "-c", "core.autocrlf=false",
                                         "archive", "--format=zip", REV, "src", "Cargo.toml", "Cargo.lock"])
    with zipfile.ZipFile(io.BytesIO(source)) as archive:
        for file in archive.namelist():
            if file in {"Cargo.toml", "Cargo.lock"} or file.startswith("src/"):
                if file not in {"src/phone_yt/tv.rs", "src/phone_yt/webview.rs", "src/phone_yt/icon.rs"}:
                    archive.extract(file, CRATE)
    run("git", "apply", "--whitespace=nowarn", "--directory=" + CRATE.relative_to(ROOT).as_posix(),
        ADAPTER / "phone.patch")
    manifest = CRATE / "Cargo.toml"
    manifest.write_text(manifest.read_text(encoding="utf-8").replace(
        'name = "larp_phone_web"', 'name = "digamma"'), encoding="utf-8")
    shutil.copyfile(ADAPTER / "player.rs", CRATE / "src/phone_yt/player.rs")
    shutil.copyfile(OUTPUT / "assets/icon.rgba", CRATE / "src/phone_yt/icon.rgba")


def vodka(test=False):
    prepare()
    env = os.environ.copy()
    cargo = ROOT / "build/cargo"
    if (cargo / "bin/cargo.exe").is_file():
        env.update(CARGO_HOME=str(cargo), RUSTUP_HOME=str(ROOT / "build/rustup"))
        env["PATH"] = str(cargo / "bin") + os.pathsep + env["PATH"]
    target = CRATE / "target"
    env["CARGO_TARGET_DIR"] = str(target)
    # Keep machine-specific paths out of panic messages in the published DLL.
    if "CARGO_ENCODED_RUSTFLAGS" in env:
        flags = env["CARGO_ENCODED_RUSTFLAGS"].split("\x1f")
    else:
        flags = env.get("RUSTFLAGS", "").split()
    paths = {ROOT: "/digamma", Path(env.get("CARGO_HOME", Path.home()/".cargo")): "/cargo"}
    env["CARGO_ENCODED_RUSTFLAGS"] = "\x1f".join(flags + [
        f"--remap-path-prefix={path}={dest}" for path, dest in paths.items()
    ])
    driver = shutil.which("cargo", path=env["PATH"])
    if not driver:
        raise SystemExit("Install Rust for x86_64-pc-windows-msvc or use --desktop.")
    command = [driver, "test" if test else "build", "--release", "--locked",
               "--lib", "--no-default-features", "--features", "phone"]
    agility = env.get("DIGAMMA_TEST_AGILITY") if test else None
    # Enable the installed VODKA SDK only for the disposable test process.
    script = CRATE / "build.rs"
    if agility:
        script.write_text('fn main() {\n'
                          ' println!("cargo:rustc-link-arg=/EXPORT:D3D12SDKVersion,DATA");\n'
                          ' println!("cargo:rustc-link-arg=/EXPORT:D3D12SDKPath,DATA");\n}\n')
    else:
        script.unlink(missing_ok=True)
    if test:
        from pc.build import SKINS
        # Read each illustrated skin at test time, keeping artwork out of the test binary.
        env["DIGAMMA_TEST_SKINS"] = ",".join(name for name in SKINS if name)
        scratch = OUTPUT / "tests/bridge"
        scratch.mkdir(parents=True, exist_ok=True)
        env["DIGAMMA_TEST_PLAYER"] = str(scratch / "Player.dll")
        shutil.copyfile(OUTPUT / "Digamma/Player.dll", env["DIGAMMA_TEST_PLAYER"])
        args = ["--test-threads=1", "--nocapture"]
        if agility:
            output = subprocess.check_output([*command, "--no-run", "--message-format=json"],
                                             env=env, cwd=CRATE)
            messages = (json.loads(line) for line in output.splitlines())
            exe = next(m["executable"] for m in messages if m.get("executable"))
            (scratch / "D3D12").mkdir(exist_ok=True)
            shutil.copyfile(Path(agility) / "D3D12Core.dll", scratch / "D3D12/D3D12Core.dll")
            shutil.copyfile(exe, scratch / "phone-test.exe")
            command = [scratch / "phone-test.exe", *args]
        else:
            command += ["--", *args]
    subprocess.run(command, env=env, cwd=CRATE, check=True)
    if not test:
        shutil.copyfile(target / "release/digamma.dll", OUTPUT / "Digamma.dll")
        print(f"Built VODKA mod in {OUTPUT}")


if __name__ == "__main__":
    vodka("--test" in sys.argv)
