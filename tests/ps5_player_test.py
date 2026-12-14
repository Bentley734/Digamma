"""Run after build_ps5.py and build_pc.py --test on Windows. No console required."""
import os
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from build_pc import PCBuild, run


def main():
    sdk = Path(os.environ["FRUITBASKET"]).resolve()
    roms = ROOT / "build/pc/tests/roms"
    out = ROOT / "build/ps5-tests"
    flags = ("-Wall", "-Wextra", "-Werror", "-Ibuild/ps5", f"-I{sdk / 'sdk/runtime'}")
    builder = PCBuild()
    library = builder.cores()

    def executable(name, *sources, extra=()):
        objects = [builder.compile(s, (*flags, *extra)) for s in sources]
        return builder.link(out / f"{name}.exe", [*objects, library])

    run(executable("runtime", "tests/ps5_runtime_test.c"))
    run(executable("controls", "tests/controls_input_test.c"))
    run(executable("frame", "tests/frame_test.c"))
    run(builder.link(out / "presentation.exe",
                     [builder.compile(s, flags) for s in ("tests/presentation_test.c", "presentation.c")],
                     ["-pthread"]))
    states = executable("states", "tests/ps5_states_test.c", "ps5_states.c")
    with TemporaryDirectory(dir=out) as scratch:
        run(states, roms, scratch)

    player = executable("player", "app.c", "ps5_states.c", "ps5_skins.c",
                        "tests/presentation_sync.c", "tests/app_flow_test.c", extra=("-DDIGAMMA_DUAL",))
    for old_profile in (2, 3):
        with TemporaryDirectory(dir=out) as scratch:
            shutil.copytree(roms, Path(scratch) / "roms")
            (Path(scratch) / "buttons").write_text(str(old_profile))
            (Path(scratch) / "audio-output").write_text("1")
            run(player, scratch, f"upgrade-{old_profile}")
    with TemporaryDirectory(dir=out) as scratch:
        shutil.copytree(roms, Path(scratch) / "roms")
        run(player, scratch)
        run(player, scratch, "restart")
        run(player, scratch, "compat17-from-upstream")
        run(player, scratch, "compat17-hd-from-upstream")
        run(player, scratch, "compat17-hdw-from-upstream")
    for host in ("compat17", "compat17-hd", "compat17-hdw"):
        with TemporaryDirectory(dir=out) as scratch:
            cabinet = Path(shutil.copytree(roms, Path(scratch) / "roms"))
            demo = next((cabinet / "GB").glob("*.gb"))
            for n in range(5):
                shutil.copyfile(demo, cabinet / "GB" / f"Page test {n}.gb")
            skins = Path(scratch) / "skins"
            skins.mkdir()
            shutil.copyfile(ROOT / "assets/pikachu.png", skins / "Custom panel.PNG")
            shutil.copyfile(ROOT / "assets/rayquaza-sp.png", skins / "Custom SP.png")
            run(player, scratch, host)
            run(player, scratch, f"{host}-restart")
            run(player, scratch, f"upstream-from-{host}")


if __name__ == "__main__":
    main()
