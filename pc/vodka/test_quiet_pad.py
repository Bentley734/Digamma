"""Isolated SDL3 gamepad check. Run with --dry-run or the test-only DLL path.
SPDX-License-Identifier: GPL-3.0-only
"""
import argparse
from contextlib import ExitStack
import ctypes as C
import os
from pathlib import Path

Rumble = C.CFUNCTYPE(C.c_bool, C.c_void_p, C.c_uint16, C.c_uint16)


class VirtualJoystick(C.Structure):
    """SDL_VirtualJoystickDesc with unused optional pointers and callbacks null."""
    _fields_ = [
        ("version", C.c_uint32), ("type", C.c_uint16), ("padding", C.c_uint16),
        ("vendor", C.c_uint16), ("product", C.c_uint16),
        ("axes", C.c_uint16), ("buttons", C.c_uint16), ("unused", C.c_uint16 * 6),
        ("button_mask", C.c_uint32), ("axis_mask", C.c_uint32),
        ("name", C.c_char_p), ("optional", C.c_void_p * 5),
        ("rumble", Rumble), ("unused_callbacks", C.c_void_p * 5),
    ]


# SDL_GamepadButton order. Deliberately rotate the four physical face buttons.
BUTTONS = ("a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick",
           "leftshoulder", "rightshoulder", "dpup", "dpdown", "dpleft", "dpright",
           "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad",
           "misc2", "misc3", "misc4", "misc5", "misc6")
RAW = dict(zip(BUTTONS, (3, 0, 1, 2, *range(4, len(BUTTONS)))))
AXES = ("leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger")
# Swap stick and trigger inputs and invert both vertical axes and RT.
STANDARD = tuple((i, False) for i in range(len(AXES)))
CUSTOM = ((4, False), (3, True), (5, False), (1, True), (0, False), (2, True))
OFF, QUIET, STICKS = range(3)
NEUTRAL = (0,) * len(AXES)
CHORDS = [{v, h} for v in ("dpup", "dpdown") for h in ("dpleft", "dpright")]
CHORDS.append({"leftstick", "rightstick"})


def main(dll):
    # Process-local only. Never open a hardware device or use saved profiles.
    for key in list(os.environ):
        if key.startswith(("SDL_JOYSTICK_", "SDL_GAMECONTROLLER")):
            del os.environ[key]
    os.environ["SDL_XINPUT_ENABLED"] = "0"
    for driver in ("HIDAPI", "WGI", "GAMEINPUT", "GAMEINPUT_RAW", "RAWINPUT", "DIRECTINPUT"):
        os.environ["SDL_JOYSTICK_" + driver] = "0"
    default = Path(os.environ["LOCALAPPDATA"]) / "VODKA" / "SDL3.dll"
    sdl = C.CDLL(str(Path(os.environ.get("DIGAMMA_TEST_SDL", default)).resolve(strict=True)))

    def bind(name, result, *args):
        fn = getattr(sdl, "SDL_" + name)
        fn.restype, fn.argtypes = result, args
        return fn

    ptr, uid, boolean = C.c_void_p, C.c_uint32, C.c_bool
    error = bind("GetError", C.c_char_p)
    attach = bind("AttachVirtualJoystick", uid, C.POINTER(VirtualJoystick))
    detach = bind("DetachVirtualJoystick", boolean, uid)
    mapping = bind("SetGamepadMapping", boolean, uid, C.c_char_p)
    open_pad = bind("OpenGamepad", ptr, uid)
    close_pad = bind("CloseGamepad", None, ptr)
    joystick = bind("GetGamepadJoystick", ptr, ptr)
    set_button = bind("SetJoystickVirtualButton", boolean, ptr, C.c_int, boolean)
    get_button = bind("GetGamepadButton", boolean, ptr, C.c_int)
    set_axis = bind("SetJoystickVirtualAxis", boolean, ptr, C.c_int, C.c_int16)
    get_axis = bind("GetGamepadAxis", C.c_int16, ptr, C.c_int)
    rumble = bind("RumbleGamepad", boolean, ptr, C.c_uint16, C.c_uint16, uid)
    update = bind("UpdateGamepads", None)
    pulses = []

    @Rumble
    def record_rumble(_, low, high):
        pulses.append((low, high))
        return True

    def check(result):
        if not result:
            raise RuntimeError(error().decode(errors="replace"))
        return result

    def remap(mode=OFF):
        active = {OFF: original, QUIET: rt, STICKS: sticks + rt}[mode]
        check(mapping(device, ("*,Digamma Test," + active).encode()))

    def lock_with_pulse(mode):
        pulses.clear()
        check(rumble(pad, 10000, 20000, 30000))
        if pulses != [(10000, 20000)]:
            raise AssertionError(f"Virtual rumble did not start: {pulses}")
        pulses.clear()
        quiet(mode, 0)
        if (0, 0) not in pulses:
            raise AssertionError("Lock did not stop active rumble")

    def send(pressed, values=NEUTRAL):
        for key, index in RAW.items():
            check(set_button(stick, index, key in pressed))
        for i, (raw, inverted) in enumerate(axes):
            # SDL joystick triggers rest at -32768. Gamepad triggers rest at 0.
            value = -32768 if i >= 4 and values[i] == 0 else values[i]
            check(set_axis(stick, raw, ~value if inverted else value))
        update()

    def expect(phase, expected=(), values=NEUTRAL):
        update()
        got = {key for i, key in enumerate(BUTTONS) if get_button(pad, i)}
        analog = tuple(get_axis(pad, i) for i in range(len(AXES)))
        if got != set(expected) or analog != values:
            raise AssertionError(f"{phase}: expected {sorted(expected)} {values}, got {sorted(got)} {analog}")

    def sweep(phase, mode=OFF):
        for keys in [{key} for key in BUTTONS] + CHORDS:
            send(keys)
            expect(f"{phase} pressing {sorted(keys)}", () if mode else keys)
        for i, axis in enumerate(AXES[:len(axes)]):
            for val in ((-32768, 32767) if i < 4 else (32767,)):
                values = tuple(val if j == i else 0 for j in range(len(axes)))
                send((), values)
                allowed = mode == OFF or axis == "righttrigger" or (mode == STICKS and i < 4)
                expect(f"{phase} moving {axis}", (), values if allowed else NEUTRAL)
        if axes:
            # Compare partial pulls with the original SDL response. A threshold
            # or hardcoded physical axis would break acceleration while driving.
            raw, inverted = axes[5]
            send(())
            response = []
            for value in (-32768, -16384, 0, 8000, 16384, 23500, 32767, 11200, -32768):
                check(set_axis(stick, raw, ~value if inverted else value))
                update()
                response.append(get_axis(pad, 5))
            if phase == "before lock":
                curves[product] = response
            if len(set(response)) < 5 or response != curves[product]:
                raise AssertionError(f"{phase} altered RT response on pad {product}: {response}")
        send(())
        expect(phase + " released")
        if mode and any(low or high for low, high in pulses):
            raise AssertionError(f"{phase}: unexpected rumble {pulses}")

    with ExitStack() as session:
        check(bind("Init", boolean, uid)(0x2000))  # SDL_INIT_GAMEPAD
        session.callback(bind("Quit", None))
        if bind("HasJoystick", boolean)():
            raise RuntimeError("Refusing to run with a non-test joystick present")
        if dll:
            quiet = C.CDLL(str(dll.resolve(strict=True))).digamma_test_quiet
            quiet.argtypes, quiet.restype = (C.c_int, C.c_int), None
        else:
            # Prove the bindings and expectations work without the adapter.
            def quiet(mode, buttons_held):
                if mode:
                    remap(mode)
                    check(rumble(pad, 0, 0, 0))
                elif not buttons_held:
                    remap()

        curves = {}
        # Replace the button-only pad while locked, then replug the analog pad
        # with the same GUID and a new instance ID, without resetting its map.
        for mode, product, replug in (
            (QUIET, 1, False), (QUIET, 2, False), (QUIET, 2, True),
            (STICKS, 3, False), (STICKS, 4, False), (STICKS, 4, True),
            (QUIET, 5, False), (QUIET, 5, True),
        ):
            with ExitStack() as connection:
                axes = {2: STANDARD, 4: CUSTOM, 5: STANDARD}.get(product, ())
                bindings = [f"{axis}:a{raw}{'~' if inverted else ''},"
                            for axis, (raw, inverted) in zip(AXES, axes)]
                if product == 5:
                    bindings[5] = "righttrigger:+a5,"
                sticks = "".join(bindings[:4])
                rt = "".join(bindings[5:])
                original = "".join(f"{key}:b{index}," for key, index in RAW.items())
                original += "".join(bindings)
                desc = VirtualJoystick(version=C.sizeof(VirtualJoystick), type=1, vendor=0xd16a,
                                       product=product, axes=len(axes), buttons=len(BUTTONS),
                                       name=b"Digamma Test", rumble=record_rumble)
                device = check(attach(C.byref(desc)))
                connection.callback(detach, device)
                if not replug:
                    remap()
                pad = check(open_pad(device))
                connection.callback(close_pad, pad)
                stick = check(joystick(pad))
                send(())
                if not replug:
                    sweep("before lock")
                    lock_with_pulse(mode)
                else:
                    quiet(mode, 0)
                sweep("replugged" if replug else "locked", mode)
                if replug:
                    quiet(OFF, 0)
                    sweep("hidden")
                    continue
                if axes and mode == STICKS:
                    # Change the lock live while buttons, both sticks and both
                    # triggers are held. Polling again must retain the bindings.
                    motion = (12345, -23456, -13579, 24680, 32767, 32767)
                    held = {"a", "leftstick", "rightstick", "dpright"}
                    send(held, motion)
                    previous = mode
                    for current in (QUIET, STICKS, STICKS, QUIET, STICKS):
                        quiet(current, 1)
                        # SDL resets trigger samples when a mapping changes.
                        # A normal adapter poll must preserve a held trigger
                        # even when the controller has not sent a new report.
                        if current != previous or not dll:
                            send(held, motion)
                        previous = current
                        expect(f"held switch to {current}", (),
                               (motion[:4] if current == STICKS else NEUTRAL[:4]) + (0, 32767))
                send({"a", "b", "x", "y", "dpdown", "dpright", "leftstick", "rightstick"})
                quiet(OFF, 1)
                expect("unlock while held")
                send({"y", "dpdown"})
                quiet(OFF, 1)
                expect("partial release")
                send(())
                quiet(OFF, 0)
                sweep("after release")
                lock_with_pulse(mode)
                sweep("relocked", mode)
    print("Virtual SDL3 controller passed", "(adapter)" if dll else "(dry run, SDL bindings only)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--dry-run", action="store_true")
    mode.add_argument("dll", type=Path, nargs="?")
    main(parser.parse_args().dll)
