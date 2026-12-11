# Digamma 0.2.5 preview

Digamma runs retro cartridge games on the GTA VI phone through FruitBasket.

## Install with Cyberduck

1. Close GTA VI. Create `/data/fruitbasket/apps/digamma/` on the PS5 if the folder does not already exist. Copy `app.elf`, `app.json`, and `icon.bc7` from `build/` if you built from source, or from `upload/data/fruitbasket/apps/digamma/` if you have an install ZIP. For updates, copy the files into your existing `digamma` folder to keep your ROMs, saves, and settings together.
2. Create the `roms/` system folders from the table below and add your cartridges. An install ZIP may already include the folders and original test cartridges.
3. Upload the Compat10 ELF from [FruitBasket Compat](https://github.com/Bentley734/FruitBasket-compat) to `/data/fruitbasket/`. Load it after a fresh PS5 boot, then start GTA VI.
4. Open **Digamma** on the phone and choose a system. Select a cartridge and choose **Play selected cartridge**. Circle returns to the cartridge list and saves battery RAM where supported. Press Circle again to return to **Systems**.

## Cartridges

| Folder | Files | Core and scope |
| --- | --- | --- |
| `roms/GB/` | `.gb` | [binjgb](https://github.com/binji/binjgb) |
| `roms/GBC/` | `.gbc` | binjgb |
| `roms/GBA/` | `.gba` | [mGBA](https://github.com/mgba-emu/mgba/releases/tag/0.10.5) |
| `roms/NES/` | `.nes` | [FCEUmm](https://github.com/libretro/libretro-fceumm), iNES and NES 2.0 |
| `roms/SNES/` | `.sfc`, `.smc` | [LakeSnes](https://github.com/angelo-wf/LakeSnes), standard mappings and CX4. Other enhancement hardware is unsupported. |
| `roms/Genesis/` | `.md`, `.gen`, `.bin` | [ClownMDEmu](https://github.com/Clownacy/clownmdemu-core), raw cartridge images and standard battery SRAM. Sega CD, 32X, and EEPROM saves are unsupported. |

Add cartridge files to the corresponding system folders and select **Refresh**. Digamma also groups cartridges directly in `roms/` by their file extensions. You can move a cartridge into its system folder and keep its existing save by keeping the cartridge's filename. If the same filename appears in both places, Digamma uses the organized copy.

The preview has single-player controller input and silent playback. Digamma runs the core at the cartridge system’s native rate. The default **Video · 30 FPS** setting sends alternate frames to the phone. This gives about 30 updates per second for a roughly 60 Hz cartridge and 25 for a 50 Hz PAL cartridge. To send each new frame with Compat10, select **Video · Native** on the Systems screen. The video choice is saved in the app folder.

## Gameplay themes

Select **Theme** on the Systems screen to cycle through **Pocket Black**, **Atomic Purple**, and **Plain**. The choice is saved in the app folder. The two handheld themes fit each game's display aspect ratio inside a black screen with illustrated controls below it. Play with the DualSense. Choose **Plain** for the larger video viewport and on-screen button mapping.

The build generates a Digamma icon and both handheld themes by default. You can supply your own artwork by putting a square image at `icon.webp` and portrait skins at `assets/pocket-black.png` and `assets/atomic-purple.png` before building. The skin packer crops excess space from the top and checks that the play area stays opaque black.

## DualSense controls

| System | Face buttons | Other buttons |
| --- | --- | --- |
| GB, GBC, NES | Cross = A, Square = B | L1 = Select, R1 = Start |
| GBA | Cross = A, Square = B | L1 = Select, R1 = Start, L2 = L, R2 = R |
| SNES | Cross = A, Square = B, Triangle = X, L3 = Y | L1 = Select, R1 = Start, L2 = L, R2 = R |
| Genesis | Cross = A, Square = B, Triangle = C | L1 = Mode, R1 = Start, L2 = X, R2 = Y, L3 = Z |

The D-pad moves in every system. Circle returns to the current system’s cartridge list. L3 is a press on the left stick.

## Test cartridges

| Cartridge | What to try |
| --- | --- |
| `Digamma-GBC-demo.gbc` | Move the pattern with the D-pad, Cross or Square |
| `Digamma-Refresh-Test.gbc` | The bars change on every Game Boy Color frame during playback |
| `Digamma-GBA-demo.gba` | L2 or R2 changes the color. Cross writes a battery save. |
| `Digamma-NES-demo.nes` | Cross changes the color |
| `Digamma-SNES-demo.sfc` | Square changes the color and writes a battery save |
| `Digamma-Genesis-demo.md` | Cross changes the color and writes a battery save |

To check the visible refresh rate, play `Digamma-Refresh-Test.gbc` and record the phone screen for about 10 seconds at 120 fps or higher. Keep all 10 bars in frame. The left and right bars are black and white references. The eight middle bars encode the frame counter in Gray code, most significant bit first.

`/data/fruitbasket/apps/digamma/digamma.log` records emulator steps, output samples, timeline resyncs, and send failures. `/data/fruitbasket/phoned/phoned.log` records the UDP receive buffer size, complete and incomplete frames, and texture writes. A recording measures how many of those updates the phone actually shows.

## Build

Use the PS5 payload SDK, LLVM, Python, Pillow and NumPy. Check out [FruitBasket Compat](https://github.com/Bentley734/FruitBasket-compat) next to Digamma and run the following from this repository with your SDK and LLVM paths.

```powershell
python -m pip install Pillow NumPy
python build_windows.py --sdk C:/path/to/ps5-payload-sdk --llvm C:/path/to/llvm/bin --fruitbasket ../FruitBasket-compat
```

The app files are written to `build/`. Generate an original GBC test cartridge with `python tests/make_demo_rom.py build/Digamma-GBC-demo.gbc` or the motion test with `python tests/make_refresh_demo.py build/Digamma-Refresh-Test.gbc`.

## Licenses and credits

See [LICENSE](LICENSE) for Digamma's GPLv3 license. Bundled emulator cores carry their own licenses and notices. See [binjgb’s source notice](vendor/binjgb/SOURCE.txt) and each core’s `UPSTREAM.md` for pinned revisions and attribution. The BC7 encoder is adapted from hadobedo’s FruityFish.
