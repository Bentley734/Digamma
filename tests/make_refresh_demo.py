"""Generate an original GBC ROM that changes a visible counter every vblank."""

import argparse
from pathlib import Path

ENTRY = 0x150


def build_rom() -> bytes:
    code = bytearray()

    def emit(*values):
        code.extend(values)

    def store_io(register, value):
        emit(0x3E, value, 0xE0, register)  # LD A,value; LDH [register],A

    def branch(opcode, target):
        distance = target - (len(code) + 2)
        assert -128 <= distance <= 127
        emit(opcode, distance & 0xFF)

    emit(0xF3, 0xAF, 0xE0, 0x40)  # DI; XOR A; switch off LCD during setup.
    emit(0x21, 0x00, 0x80)  # LD HL,$8000, the first background tile.
    emit(*([0x22] * 16))  # Tile 0: a black reference.
    emit(0x3E, 0xFF, *([0x22] * 16))  # Tile 1: a white reference.
    emit(0xAF, 0x06, 8 * 16)  # XOR A; LD B,128. Start all eight bit tiles black.
    clear = len(code)
    emit(0x22, 0x05)  # LD [HL+],A; DEC B.
    branch(0x20, clear)  # JR NZ.

    store_io(0x47, 0xE4)  # DMG palette fallback.
    store_io(0x68, 0x80)  # GBC background palette 0, auto-increment.
    for value in (0, 0, 0, 0, 0, 0, 0xFF, 0x7F):
        store_io(0x69, value)

    emit(0x21, 0x00, 0x98, 0x16, 18)  # LD HL,$9800; LD D,18 visible rows.
    row = len(code)
    # Two columns per band, in order: black, Gray code MSB through LSB, white.
    for tile in (0, 2, 3, 4, 5, 6, 7, 8, 9, 1):
        emit(0x3E, tile, 0x22, 0x22)
    emit(0x01, 12, 0, 0x09, 0x15)  # LD BC,12; ADD HL,BC; DEC D.
    branch(0x20, row)

    store_io(0x42, 0)  # Start with the background aligned to the screen.
    store_io(0x43, 0)
    store_io(0x40, 0x91)  # Enable the LCD, background and the unsigned tile range.
    emit(0x16, 0)  # LD D,0, the frame counter.
    live = len(code)
    emit(0xF0, 0x44, 0xFE, 144)  # LDH A,[LY]; CP 144.
    branch(0x30, live)  # Wait for visible scanlines.
    blank = len(code)
    emit(0xF0, 0x44, 0xFE, 144)
    branch(0x38, blank)  # Wait for vblank to make the whole update before scanout.
    emit(0x14, 0x7A, 0xCB, 0x3F, 0xAA, 0x47)  # D++; B = D ^ (D >> 1).
    emit(0x21, 0x20, 0x80)  # LD HL,$8020, the first bit tile.
    for _ in range(8):
        emit(0xCB, 0x20, 0x9F, *([0x22] * 16))  # SLA B; SBC A,A; fill tile with 00 or FF.
    address = ENTRY + live
    emit(0xC3, address & 0xFF, address >> 8)  # JP live.

    rom = bytearray(32768)
    rom[0x100:0x104] = bytes((0x00, 0xC3, ENTRY & 0xFF, ENTRY >> 8))
    rom[0x134:0x142] = b"DIGAMMA MOTION"
    rom[0x143] = 0x80  # CGB capable.
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    rom[ENTRY:ENTRY + len(code)] = code
    rom[0x14E:0x150] = (sum(rom) & 0xFFFF).to_bytes(2, "big")
    return bytes(rom)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(build_rom())
