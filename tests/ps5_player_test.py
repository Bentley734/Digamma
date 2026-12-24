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

    def executable(name, *sources):
        objects = [builder.compile(s, flags) for s in sources]
        return builder.link(out / f"{name}.exe", [*objects, library])

    run(executable("runtime", "tests/ps5_runtime_test.c"))
    run(executable("phone_audio", "tests/phone_audio_test.c"))
    run(executable("controls", "tests/controls_input_test.c"))
    run(executable("frame", "tests/frame_test.c"))
    run(builder.link(out / "presentation.exe",
                     [builder.compile(s, flags) for s in ("tests/presentation_test.c", "presentation.c")],
                     ["-pthread"]))
    states = executable("states", "tests/ps5_states_test.c", "ps5_states.c")
    with TemporaryDirectory(dir=out) as scratch:
        run(states, roms, scratch)

    player = executable("player", "app.c", "ps5_states.c", "ps5_skins.c",
                        "tests/presentation_sync.c", "tests/app_flow_test.c")
    with TemporaryDirectory(dir=out) as scratch:
        (Path(scratch) / "volume").write_text("20")
        icon = Path(scratch) / "app-icon"
        menu = Path(scratch) / "menu-style"
        for style in range(8):
            # The first run defaults to Match theme. Every later launch reads
            # the icon saved by the previous process, including wraparound.
            for choice in range(9):
                menu.write_text(str(style))
                run(player, scratch, f"cold-art-{style}-{choice}")
                assert icon.read_text() == str((choice + 1) % 9)
                assert menu.read_text() == str((style + 1) % 8)
        for invalid in ("9", "bad"):
            menu.write_text("5")
            icon.write_text(invalid)
            run(player, scratch, "cold-art-5-0")
        print("All 72 Digamma icon and splash choices passed startup, menu changes and exit.")
    with TemporaryDirectory(dir=out) as scratch:
        shutil.copytree(roms, Path(scratch) / "roms")
        lock = Path(scratch) / "control-lock"
        for initial in ("on", "off", "on"):
            run(player, scratch, f"lock-{initial}")
            assert lock.read_text() == ("0" if initial == "on" else "1")
        lock.write_text("invalid")
        run(player, scratch, "lock-on")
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


if __name__ == "__main__":
    main()
