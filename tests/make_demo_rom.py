"""Build the original Digamma tile-scroll demo from SM83 opcodes."""

import argparse
from pathlib import Path

ENTRY = 0x150


def build_rom(color: bool, battery: bool) -> bytes:
    code = bytearray()
    labels: dict[str, int] = {}
    jumps: list[tuple[int, str]] = []

    def emit(*values):
        code.extend(values)

    def store_io(register, value):
        emit(0x3E, value, 0xE0, register)  # LD A,n; LDH [register],A

    def branch(opcode, target):
        emit(opcode, 0)
        jumps.append((len(code) - 1, target))

    emit(0xF3, 0xAF, 0xE0, 0x40)  # DI; XOR A; turn off LCD during tile writes
    emit(0x21, 0x00, 0x80)  # LD HL, $8000
    # Each pixel of the repeating diamond uses one of four original colors.
    rows = ["00111100", "01222210", "12333321", "12300321",
            "12300321", "12333321", "01222210", "00111100"]
    for row in rows:
        for plane in range(2):
            packed = sum(((int(pixel) >> plane) & 1) << (7 - i)
                         for i, pixel in enumerate(row))
            emit(0x3E, packed, 0x22)  # LD A,n; LD [HL+],A
    store_io(0x47, 0xE4)
    if color:
        store_io(0x68, 0x80)  # Background palette 0, with index auto-increment
        for palette_color in (0x0421, 0x2E45, 0x5FB3, 0x7FFF):
            store_io(0x69, palette_color & 0xFF)
            store_io(0x69, palette_color >> 8)
    if battery:
        emit(0x3E, 0x0A, 0xEA, 0x00, 0x00)  # Enable cartridge RAM
    store_io(0x40, 0x91)

    labels["loop"] = len(code)
    store_io(0x00, 0x20)  # Select directions (active low)
    emit(0xF0, 0x00, 0x2F, 0xE6, 0x0F)
    branch(0x28, "no_direction")
    emit(0xE0, 0x42)  # Latch the offset so it is visible on a slow display.
    labels["no_direction"] = len(code)
    store_io(0x00, 0x10)  # Select action buttons
    emit(0xF0, 0x00, 0xE6, 0x01)
    branch(0x28, "a_pressed")
    if battery:
        emit(0xFA, 0x00, 0xA0, 0xFE, 0x6D)  # LD A,[$A000]; CP $6D
        branch(0x28, "scrolled")
    emit(0xF0, 0x00, 0xE6, 0x02)
    branch(0x28, "b_pressed")
    branch(0x18, "loop")

    labels["a_pressed"] = len(code)
    if battery:
        emit(0x3E, 0x6D, 0xEA, 0x00, 0xA0)  # Writes a test marker to battery RAM
    labels["scrolled"] = len(code)
    store_io(0x43, 3)
    branch(0x18, "loop")
    labels["b_pressed"] = len(code)
    store_io(0x43, 5)
    branch(0x18, "loop")

    for offset, target in jumps:
        distance = labels[target] - offset - 1
        assert -128 <= distance <= 127
        code[offset] = distance & 0xFF

    rom = bytearray(32768)
    rom[0x100:0x104] = bytes((0x00, 0xC3, ENTRY & 0xFF, ENTRY >> 8))
    rom[0x134:0x141] = b"DIGAMMA DEMO".ljust(13, b"\0")
    rom[0x143] = 0x80 if color else 0
    rom[0x147] = 0x03 if battery else 0
    rom[0x149] = 0x02 if battery else 0
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    rom[ENTRY:ENTRY + len(code)] = code
    checksum = sum(rom) & 0xFFFF
    rom[0x14E:0x150] = checksum.to_bytes(2, "big")
    return bytes(rom)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--gb", action="store_true", help="generate the monochrome cartridge")
    parser.add_argument("--battery", action="store_true", help="enable test battery memory")
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(build_rom(not args.gb, args.battery))
