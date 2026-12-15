<img align="right" width="80" height="80" alt="Digamma palm icon" src="icon.png">

# Digamma for PS5 · v0.4.12

**[Download the PS5 installer](https://github.com/Bentley734/Digamma/releases/download/v0.4.12/install-digamma.elf)** · [Full ZIP with manual files and demos](https://github.com/Bentley734/Digamma/releases/download/v0.4.12/Digamma-PS5-v0.4.12.zip) · [Official FruitBasket v0.2.9](https://github.com/hadobedo/FruitBasket/releases/tag/v0.2.9) · [Windows version](https://github.com/Bentley734/Digamma-PC)

Play Game Boy, Game Boy Color, Game Boy Advance, NES, Super Nintendo and Genesis cartridges on the iFruit phone. **Use [official FruitBasket v0.2.9](https://github.com/hadobedo/FruitBasket/releases/tag/v0.2.9)** for app audio, Options as Start, HD skins and all eight menu styles. No custom FruitBasket build is required. The same installer still works on compat17 and compat17 HD.

| Phone launch | Quick Resume | Game selection | Settings | Hold L1 for controls |
| :---: | :---: | :---: | :---: | :---: |
| ![One-second Digamma splash](docs/ps5/ps5-splash.png) | ![Quick Resume selected above all six systems](docs/ps5/ps5-quick-resume.png) | ![Game Boy Color browser](docs/ps5/ps5-browser.png) | ![Vice Pink Dark settings with Sound set to Both](docs/ps5/ps5-settings.png) | ![Game Boy Color demo with the guide held open](docs/ps5/ps5-controls-gbc.png) |

*Desktop previews rendered with the FruitBasket SDK and original demo cartridges.*

## What changed in v0.4.12

- **Open Digamma from the phone** to see the same splash artwork as on PC for one second. The library opens automatically. Going back from Settings or a game skips the splash.
- **Quick Resume** is the first row and starts selected when a recent cartridge is available. Press **Cross** to continue. With no recent cartridge, focus starts on **Game Boy**.

Official FruitBasket v0.2.9 and compat17 HD with wallpaper support can show the splash. Original compat17 and earlier HD builds open the library directly and get the same Quick Resume behavior.

## Audio and controls from v0.4.11

Thank you to [hadobedo](https://github.com/hadobedo) for [PR #2](https://github.com/Bentley734/Digamma/pull/2), the FruitBasket audio integration, controller changes, guide fixes and console testing of the original PR.

- **Sound** routes game audio through FruitBasket. Choose TV, Controller, Both or None. FruityMusic keeps its own music source.
- **Options** acts as Start on FruitBasket v0.2.9. **Circle** stays in the cartridge. Use **L1 + R3** to exit and **R3** alone for Game tools.
- **Settings → Buttons** offers Standard, Square/Triangle and X/O swapped. **L3** supports hold or toggle for fast-forward. R2 stays available to GTA.
- The **L1 guide** shows each control on one line and closes when you release L1. The browser shows the exit shortcut before launch.

The v0.4.12 tests cover simulated launches, navigation, controls, skins, audio and save restores. Final rendering and live radio playback still need a PS5 check.

## Menu styles

Choose **Settings → Menu style** and press **Left / Right** to try the eight PC styles. Each change takes effect immediately. Digamma saves your choice in `menu-style` and restores it on compat17, compat17 HD and upstream, even when you switch hosts.

![The eight Digamma menu styles on compat17 HD](docs/ps5/ps5-menu-styles.png)

*FruitBasket SDK previews of the compat17 HD library. The four designs are iPhone, Liquid Glass, Golden Hour and Vice Pink. Each has a dark variant.*

The wallpaper-capable HD host uses the same background images as upstream. Original compat17 and earlier HD hosts use native backgrounds. The menu style and controller skin are separate choices.

[Game tools](docs/ps5/ps5-game-tools.png) · [Compat17 HD library](docs/ps5/ps5-compat17-home.png) · [Compat17 HD Settings](docs/ps5/ps5-compat17-settings.png) · [Compat17 HD gameplay](docs/ps5/ps5-compat17-hd.png)

## Install or upgrade

1. Close GTA VI and back up `/data/fruitbasket/apps/digamma/`, especially `saves/` and `states/`.
2. Use the included `install-digamma.elf` with your existing PS5 ELF loader. For a manual install, copy just `app.elf`, `app.json` and `icon.bc7` from `data/fruitbasket/apps/digamma/` into the matching folder on the console. Keep the existing folders and settings. Choose one installation method.
3. Start [official FruitBasket v0.2.9](https://github.com/hadobedo/FruitBasket/releases/tag/v0.2.9). The Digamma installer updates only the app. Run a single host per session.
4. Open Digamma in GTA VI. Select a system, highlight a game and press **Cross (X)**. Release Cross as the game opens so the launch press stays out of the game. You can keep R2 held.
5. To try an original test cartridge from the full ZIP, copy a file from `demos/` to the matching system folder under `roms/` and choose **Refresh**. The installer leaves these demos out of your library.

If you switch hosts, restart Digamma after the new host is running. If the version file is unavailable at startup, Digamma defaults to upstream. Fully close GTA VI when upgrading so it releases the previous layout.

### Checking startup

The **Cartridge library** should list six systems even before you add ROMs. For the recommended build, look for `Digamma 0.4.12, phone interface upstream` in `/data/fruitbasket/apps/digamma/digamma.log`. If the screen stays black, keep this log and `/data/fruitbasket/phoned/phoned.log` from the same session.

Digamma recognizes `roms/GB/`, `roms/GBC/`, `roms/GBA/`, `roms/NES/`, `roms/SNES/` and `roms/Genesis/`, plus older flat libraries in `roms/`. The game runs at its cartridge rate and the phone displays up to 30 pictures per second.

## Controls on official FruitBasket

Choose **Settings** beside **Refresh**. Press **Up / Down** to pick a row and **Left / Right** to change it. The app saves changes automatically.

| Control | During play |
| --- | --- |
| D-pad | Move. GTA retains analog movement. |
| Options | Start on v0.2.9 when FruitBasket captures Options. |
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

### Compat17 and compat17 HD

These hosts keep Circle for Back and do not send R3 to apps. **Standard** uses Cross / Square for A / B. **Square/Triangle** uses Square / Triangle. A saved X/O swap falls back to Standard here. R1 is Start, L1 is Select or Mode, and L2 / L3 are the cartridge shoulders or Genesis X / Y. Use Triangle (Cross on Square/Triangle) for SNES X or Genesis C and L1 + L3 for SNES Y or Genesis Z.

Hold **L1** for the guide. While it is visible, press **R1** to toggle mute, tap **Triangle** for Game tools or hold **Triangle** to fast-forward. The compact tools view shows the slot and timestamp.

## Game tools

Move with **D-pad up/down**. **Triangle** cancels a pending confirmation. Otherwise **Triangle** resumes play. On upstream, **R3** also resumes play. Release the buttons so the cartridge doesn't receive the menu press.

- **Save states** — Choose slot 1, 2 or 3 and press **Square**. Press it again to replace an existing state. Each occupied slot has a timestamp. Upstream also shows a screenshot.
- **Load** — Choose a manual slot or the automatic Quick Resume slot and press **Cross** twice. Returning to an older state can also roll back the cartridge's save memory.
- **Quick Resume** — Digamma takes a checkpoint about every 30 seconds during play and when leaving or hiding the game. Choose **Quick Resume** on the library screen to continue the last game, even after restarting the app. A sudden shutdown can lose progress since the last checkpoint.
- **Volume** — Left/right adjusts Digamma in 5% steps. Cross toggles mute. The gain applies only to emulator sound. Volume and fast-forward speed are also in **Settings** and persist across launches.

Continue to save in the game. Battery saves stay in `saves/`. PS5 snapshots in `states/` are specific to the core, cartridge contents and ROM path. Leave the ROM filename and location unchanged. Keep PC and PS5 snapshots separate.

## Appearance

**Compat17 HD and upstream** share the same selection, including PNG filenames. The 17 choices include 15 control panels at 384 × 384, Rayquaza SP at 256 × 456 and Plain. Only the artwork changes resolution. The game keeps its aspect ratio.

Open **Settings** beside **Refresh**. **Menu style** changes the library, cartridge browser and Settings. Move down one row to **Game skin** and press **Left / Right** to choose the controller artwork separately. Compat17 HD shows the name here and the artwork during play. Upstream also shows a preview in Settings.

**Original compat17** offers Pocket Black and Atomic Pink with 256 × 128 control panels, plus Plain. Digamma stores this choice separately in `compat17-theme`.

### Importing PNGs on compat17 HD and upstream

Drop additional PNG files into `/data/fruitbasket/apps/digamma/skins/`. Settings scans about once a second and remembers the selected filename. Use a unique name for each skin.

Use portrait art with black or transparent space above the controls. For a clamshell, use a clear rectangular opening like Rayquaza SP. **Scale → Fit** preserves the game's proportions inside the opening. Narrower games have side bars. Skin buttons are decorative. The picker allows up to 239 custom PNGs, 32 MiB per file, 8192 pixels per side and 16 megapixels per image.

## Sound and radio

**Settings → Sound** cycles through **TV**, **Controller**, **Both** and **None**. Both is the default for a new installation. **Volume** adjusts only the cartridge. Use **FruitBasket → Settings → App audio** to set device levels and controller delay.

Digamma sends one foreground stream to [FruitBasket’s app mixer](https://github.com/hadobedo/FruitBasket/blob/v0.2.9/docs/apps.md#app-audio). FruityMusic and the radio can keep playing independently. Choose **Controller** to put the cartridge on the DualSense while listening to music on the TV. Muting, opening Game tools, fast-forwarding, leaving the game or hiding the phone releases Digamma’s stream. If the mixer goes offline during play, the game continues silently until it recovers.

If you used the old **Digamma Live** workaround, select your usual station or track again in FruityMusic. Restore your previous Jellyfin configuration if you replaced it. Digamma ignores the old output preference and leaves FruityMusic’s files alone.

FruitBasket v0.2.8 supports app sound when its audio service is available. Older hosts and compat17 offer TV or None with the legacy PS5 audio path. That path can use the existing Plexify handoff. Use v0.2.9 for shared audio.

## Source and verification

Install Python 3, Pillow and NumPy. From the source folder, run `python build_ps5.py --sdk <PS5-SDK> --llvm <LLVM-bin> --fruitbasket <FruitBasket>` with the PS5 Payload SDK, the LLVM bin directory and a FruitBasket v0.2.9 checkout. The compat17 app SDK is included under `vendor/fruitbasket_compat17/`. The standard installer and manual files appear in `build/ps5/`.

Run `python tests/compat_layout_test.py`, `python tests/layout_test.py --fruitbasket <FruitBasket>` and `python tests/ps5_skins_test.py --fruitbasket <FruitBasket> --cc <clang>` for the phone layouts and artwork. On Windows with LLVM-MinGW in `build/toolchain/`, set `FRUITBASKET` to that same checkout. After building the PS5 app, run `python build_pc.py --test` to generate original test cartridges, then `python tests/ps5_player_test.py` to exercise the PS5 app with all four simulated interfaces (original compat17, older HD, updated HD and upstream), including a process restart and cross-host state restores. Run `python tests/audio_test.py --cc <clang> --fruitbasket <FruitBasket>` to check audio routing and mix a simulated radio signal with Digamma’s output using the upstream speaker mixer.

The adapters use binjgb, mGBA, FCEUmm, LakeSnes and ClownMDEmu. See `vendor/` and `cores/` in the source archive for notices and revisions. The BC7 encoder is adapted from FruityFish. The PNG reader uses stb_image. The included skins use the supplied artwork. Third-party marks and artwork belong to their respective owners.
