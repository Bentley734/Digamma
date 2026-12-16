<img align="right" width="80" height="80" alt="Digamma Vice Pink icon" src="icon.png">

# Digamma for PS5 · v0.4.18

**[Download the PS5 installer](https://github.com/Bentley734/Digamma/releases/latest/download/install-digamma.elf)** · [Official FruitBasket v0.3.0](https://github.com/hadobedo/FruitBasket/releases/tag/v0.3.0) · [Windows version](https://github.com/Bentley734/Digamma-PC)

## Description

Play Game Boy, Game Boy Color, Game Boy Advance, NES, Super Nintendo and Genesis cartridges on the iFruit phone. **Use [official FruitBasket v0.3.0](https://github.com/hadobedo/FruitBasket/releases/tag/v0.3.0)** for app audio, Options as Start, HD skins and all eight menu styles. This build targets the official host only.

Quick Resume puts your last cartridge at the top of the library. Choose a controller skin, save a state or hold L1 for the controls. The eight menu themes have matching launch screens and optional home icons.

| Phone launch | Quick Resume | Game selection | Settings | Hold L1 for controls |
| :---: | :---: | :---: | :---: | :---: |
| ![The themed launch screens](docs/ps5/ps5-splashes.png) | ![Quick Resume selected above all six systems](docs/ps5/ps5-quick-resume.png) | ![Game Boy Color browser](docs/ps5/ps5-browser.png) | ![Settings and app icon picker](docs/ps5/ps5-settings.png) | ![Game Boy Color demo with the guide held open](docs/ps5/ps5-controls-gbc.png) |

*The first image shows the eight source designs. The remaining previews use the FruitBasket SDK and original demo cartridges.*

## What changed in v0.4.18

- **Game audio** uses the same small buffer as [Digamma RN v0.1.3](https://github.com/Bentley734/Digamma-RN/releases/tag/v0.1.3). If the phone accepts only part of an audio block, Digamma keeps the remaining samples for the next write. This helps music stay steady through brief stalls.
- **Quick Resume** can save up to 50 ms early between frames to avoid writing a checkpoint and a battery save at the same time. The usual 30-second deadline still applies.
- **Controller skins** stop sending repeat copies once FruitBasket 0.3.0 confirms the artwork is on screen. Older hosts keep the usual retries.

Your original library, saves, settings and controls stay in place. Digamma RN keeps its own files.

## Home icons in v0.4.17

Use the 3×3 icon picker in **Settings → App icon**. Choose **Match theme** or pin one of the eight designs. Digamma applies the saved home icon and splash once at startup. The FruitBasket store always shows Vice Pink.

## Interface and controller updates in v0.4.14

- **Controller skins** use one fixed layout for all 17 choices and imported PNGs. Switching away from Rayquaza SP keeps the D-pad and buttons below the game. The Settings preview uses the same layout.
- **Library** shows a separate Quick Resume card with the game filename, plus six illustrated system cards and game counts.
- **Game selection** shows a cartridge for each game, a range under the title and a compact guide to in-game controls.
- **Settings and Game tools** separate labels from values. A blue outline marks the current selection, and the save preview has its own space beside the instructions.

| Pocket Black · Integer | Rayquaza SP · Fit |
| :---: | :---: |
| ![Aligned Pocket Black controls](docs/ps5/ps5-pocket-black.png) | ![SP screen and controller](docs/ps5/ps5-rayquaza-sp.png) |

*Both SDK previews show the same original 240 × 160 GBA display test. The sunset is part of the test cartridge.*

## Opening Digamma

- **New installations start at 50% volume.** Existing volume and mute settings carry over.
- **Open Digamma from the phone** to see the same splash artwork as on PC for one second. The library opens automatically. Going back from Settings or a game skips the splash.
- **Quick Resume** is the first row and starts selected when a recent cartridge is available. Press **Cross** to continue. With no recent cartridge, focus starts on **Game Boy**.

## Audio and controls from v0.4.11

Thank you to [hadobedo](https://github.com/hadobedo) for [PR #2](https://github.com/Bentley734/Digamma/pull/2), the FruitBasket audio integration, controller changes, guide fixes and console testing of the original PR.

- **Sound** routes game audio through FruitBasket. Choose TV, Controller, Both or None. FruityMusic keeps its own music source.
- **Options** acts as Start on FruitBasket v0.2.9. **Circle** stays in the cartridge. Use **L1 + R3** to exit and **R3** alone for Game tools.
- **Settings → Buttons** offers Standard, Square/Triangle and X/O swapped. **L3** supports hold or toggle for fast-forward. R2 stays available to GTA.
- The **L1 guide** shows each control on one line and closes when you release L1. The browser shows the exit shortcut before launch.

Desktop tests for v0.4.18 covered launches, controls, skins, save restores and GBA playback with brief timing gaps and a simulated radio signal. This release still needs a PS5 gameplay check.

## Menu styles and home icons

Choose **Settings → Menu style** and press **Left / Right** to try the eight PC styles. The menu changes immediately. Digamma saves your choice in `menu-style` and loads the matching one-second splash the next time Digamma starts with FruitBasket. Closing and reopening the phone keeps the current splash.

The four designs are iPhone, Liquid Glass, Golden Hour and Vice Pink. Each has a dark variant. The controller skin is independent of the menu.

In **Settings → App icon**, press **Left / Right** to move the ring around the grid. The first cell, **Auto**, selects **Match theme**, the default for a new installation. Pick any thumbnail to keep that icon across menu changes. Digamma saves the selection in `app-icon` and restores it the next time the app starts with FruitBasket. The splash always follows the menu style. Changing a setting or closing the phone leaves the current home icon in place.

[Game tools](docs/ps5/ps5-game-tools.png)

## Install or upgrade

1. Close GTA VI and back up `/data/fruitbasket/apps/digamma/`, especially `saves/` and `states/`.
2. Download [install-digamma.elf](https://github.com/Bentley734/Digamma/releases/latest/download/install-digamma.elf) and run it with your existing PS5 ELF loader. If you prefer FTP, use the manual method below instead.
3. Start [official FruitBasket v0.3.0](https://github.com/hadobedo/FruitBasket/releases/tag/v0.3.0). The Digamma installer updates only the app. Run a single host per session.
4. Open Digamma on the iFruit phone. Select a system, highlight a game and press **Cross (X)**. Release Cross as the game opens so the launch press stays out of the game. You can keep R2 held.

### Manual FTP install

From this source folder, run `python extract_ftp.py install-digamma.elf --fruitbasket <FruitBasket-sdk>`. Replace `<FruitBasket-sdk>` with the path to your extracted FruitBasket SDK. Find the three app files under `FTP/data/fruitbasket/apps/digamma/`. If you built Digamma from source, you can use the same files from `build/ps5/`.

Copy just `app.elf`, `app.json` and `icon.bc7` into `/data/fruitbasket/apps/digamma/` on the console. Keep the existing folders, saves and settings. Return to step 3 above.

### Try the original demo cartridges

The installer leaves your game library alone. On Windows with LLVM-MinGW on your PATH, run `python build_pc.py --test` in this repository to generate six original demo cartridges under `build/pc/tests/roms/`. Copy a demo into the matching system folder under `/data/fruitbasket/apps/digamma/roms/`, then choose **Refresh** in Digamma.

### Checking startup

The **Library** should list six systems even before you add ROMs. Look for `Digamma 0.4.17, phone interface upstream` in `/data/fruitbasket/apps/digamma/digamma.log`. If the screen stays black, keep this log and `/data/fruitbasket/phoned/phoned.log` from the same session.

Digamma recognizes `roms/GB/`, `roms/GBC/`, `roms/GBA/`, `roms/NES/`, `roms/SNES/` and `roms/Genesis/`, plus older flat libraries in `roms/`. The game runs at its cartridge rate and the phone displays up to 30 pictures per second.

## Controls on official FruitBasket

Choose **Settings** beside **Refresh**. Press **Up / Down** to pick a row and **Left / Right** to change it. The app saves changes automatically.

| Control | During play |
| --- | --- |
| D-pad | Move. GTA retains analog movement. |
| Options | Start on v0.2.9 or later when FruitBasket captures Options. |
| Tap L1 | Select, or Mode on Genesis. |
| Hold L1 | Show the guide. Press R1 while the guide is open to mute or unmute. |
| L1 + R3 | Leave for the page that opened the game. Release both buttons to return. |
| R3 | Pause and open Game tools. Press R3 again to resume. Circle in Game tools leaves the game. |
| L3 | Fast-forward. Choose **Hold** or **Toggle** in Settings. Targets are 1.5×, 2×, 3×, 4× and 8×. Speed depends on the cartridge and core. |
| L2 / R1 | L / R on GBA and SNES, X / Y on Genesis. R2 stays with GTA. |

| Buttons | A / B | SNES X / Y | Genesis A / B / C / Z |
| --- | --- | --- | --- |
| Standard | Cross / Circle | Triangle / Square | Square / Cross / Circle / Triangle |
| Square/Triangle | Square / Triangle | Cross / Circle | Square / Triangle / Cross / Circle |
| X/O swapped | Circle / Cross | Triangle / Square | Square / Circle / Cross / Triangle |

Without Options capture, use **R1** for Start and **L1 + L3** for the right shoulder or Genesis Y. The retired shoulder profiles migrate to their matching face buttons. Outside Play, Circle navigates the phone normally.

## Game tools

Move with **D-pad up/down**. **Triangle** cancels a pending confirmation. Otherwise **Triangle** resumes play. On upstream, **R3** also resumes play. Release the buttons so the cartridge doesn't receive the menu press.

- **Save states** — Choose slot 1, 2 or 3 and press **Square**. Press it again to replace an existing state. Each occupied slot has a timestamp. Upstream also shows a screenshot.
- **Load** — Choose a manual slot or the automatic Quick Resume slot and press **Cross** twice. Returning to an older state can also roll back the cartridge's save memory.
- **Quick Resume** — Digamma takes a checkpoint about every 30 seconds during play and when leaving or hiding the game. Choose **Quick Resume** on the library screen to continue the last game, even after restarting the app. A sudden shutdown can lose progress since the last checkpoint.
- **Volume** — Left/right adjusts Digamma in 5% steps. Cross toggles mute. The gain applies only to emulator sound. Volume and fast-forward speed are also in **Settings** and persist across launches.

Continue to save in the game. Battery saves stay in `saves/`. PS5 snapshots in `states/` are specific to the core, cartridge contents and ROM path. Leave the ROM filename and location unchanged. Keep PC and PS5 snapshots separate.

## Appearance

The 17 choices include 15 standard skins, Rayquaza SP and Plain. Every illustrated controller uses a 384 × 384 panel. Rayquaza SP also has a separate 256 × 256 upper screen surround. The game keeps its aspect ratio.

Open **Settings** beside **Refresh**. **Menu style** changes the library, cartridge browser and Settings. Move past **App icon** to **Game skin** and press **Left / Right** to choose the controller artwork separately. A preview appears in Settings.

### Importing PNGs

Drop additional PNG files into `/data/fruitbasket/apps/digamma/skins/`. Settings scans about once a second and remembers the selected filename. Use a unique name for each skin.

Use portrait art with black or transparent space above the controls. For a clamshell, use a clear rectangular opening like Rayquaza SP. **Scale → Fit** preserves the game's proportions inside the opening. Narrower games have side bars. Skin buttons are decorative. The picker allows up to 239 custom PNGs, 32 MiB per file, 8192 pixels per side and 16 megapixels per image.

## Sound and radio

**Settings → Sound** cycles through **TV**, **Controller**, **Both** and **None**. Both is the default for a new installation. **Volume** adjusts only the cartridge. Use **FruitBasket → Settings → App audio** to set device levels and controller delay.

Digamma sends one foreground stream to [FruitBasket’s app mixer](https://github.com/hadobedo/FruitBasket/blob/v0.3.0/docs/apps.md#app-audio). FruityMusic and the radio can keep playing independently. Choose **Controller** to put the cartridge on the DualSense while listening to music on the TV. Muting, opening Game tools, fast-forwarding, leaving the game or hiding the phone releases Digamma’s stream. If the mixer goes offline during play, the game continues silently until it recovers.

If you used the old **Digamma Live** workaround, select your usual station or track again in FruityMusic. Restore your previous Jellyfin configuration if you replaced it. Digamma ignores the old output preference and leaves FruityMusic’s files alone.

## Source and verification

Install Python 3, Pillow and NumPy. From the source folder, run `python build_ps5.py --sdk <PS5-SDK> --llvm <LLVM-bin> --fruitbasket <FruitBasket>` with the PS5 Payload SDK, the LLVM bin directory and a FruitBasket v0.3.0 checkout. The standard installer and manual files appear in `build/ps5/`.

Run `python tests/layout_test.py --fruitbasket <FruitBasket>` and `python tests/ps5_skins_test.py --fruitbasket <FruitBasket> --cc <clang>` for the phone layouts and artwork. On Windows with LLVM-MinGW in `build/toolchain/`, set `FRUITBASKET` to that same checkout. After building the PS5 app, run `python build_pc.py --test` to generate original test cartridges, then `python tests/ps5_player_test.py` to exercise the PS5 app with the simulated official host, including all 72 icon and splash combinations, a process restart, save restoration, skin acknowledgements and audio pacing during short stalls. Run `python tests/audio_test.py --cc <clang> --fruitbasket <FruitBasket>` for the legacy output tests and the upstream speaker mixer. The PS5 build uses `phone_audio.c`, tested by `tests/phone_audio_test.c` in the player suite.

The adapters use binjgb, mGBA, FCEUmm, LakeSnes and ClownMDEmu. See `vendor/` and `cores/` in the source archive for notices and revisions. The BC7 encoder is adapted from FruityFish. The PNG reader uses stb_image. The included skins use the supplied artwork. Third-party marks and artwork belong to their respective owners.
