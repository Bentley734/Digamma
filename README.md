<img align="right" width="80" height="80" alt="Digamma palm icon" src="icon.png">

# Digamma for PS5 · v0.4.9

**[Download the PS5 installer](https://github.com/Bentley734/Digamma/releases/download/v0.4.9/install-digamma.elf)** · [Full ZIP with manual files and demos](https://github.com/Bentley734/Digamma/releases/download/v0.4.9/Digamma-PS5-v0.4.9.zip) · [Updated compat17 HD host](https://github.com/Bentley734/Digamma/releases/download/v0.4.9/FruitBasket-compat17-live-hd.elf) · [Windows version](https://github.com/Bentley734/Digamma-PC)

Play Game Boy, Game Boy Color, Game Boy Advance, NES, Super Nintendo and Genesis cartridges on the iFruit phone. The same app works with **FruitBasket compat17**, **compat17 HD** and [upstream FruitBasket 0.2.9](https://github.com/hadobedo/FruitBasket/releases/tag/v0.2.9). It reads `/data/fruitbasket/phoned/version` once at startup and loads one phone interface. The same ROMs, battery saves, manual states and Quick Resume work across all three. Simulated phone tests passed. Console rendering, speed and audio still need a hardware check.

| Cartridge library | Settings | Atomic Purple | Rayquaza SP |
| :---: | :---: | :---: | :---: |
| ![Golden Hour library on compat17 HD](docs/ps5/ps5-compat17-home.png) | ![Vice Pink Dark with Menu style selected](docs/ps5/ps5-compat17-settings.png) | ![Game Boy Color demo with the Atomic Purple panel](docs/ps5/ps5-compat17-panel.png) | ![Game Boy Color demo in the SP screen](docs/ps5/ps5-compat17-play.png) |

*FruitBasket SDK previews of compat17 HD using demo data.*

## What changed in v0.4.9

**Compat17 HD now uses the exact upstream wallpaper images.** Install both the new HD host and Digamma v0.4.9 for this feature. Each background has its own picture slot, separate from the nine controller tiles. While the picture loads, the menu uses the selected style’s colors. Original compat17 and older HD hosts keep lightweight native backgrounds. Upstream users only need the app update.

Choose **Settings → Menu style** and press **Left / Right** to try the eight PC styles. Each change takes effect immediately. Digamma saves your choice in `menu-style` and restores it on compat17, compat17 HD and upstream, even when you switch hosts.

![The eight Digamma menu styles on compat17 HD](docs/ps5/ps5-menu-styles.png)

*FruitBasket SDK previews of the compat17 HD library. The four designs are iPhone, Liquid Glass, Golden Hour and Vice Pink. Each has a dark variant.*

The compat17 menus now cover gameplay textures with a solid layer to keep large placeholder glyphs out of the library and cartridge browser. HD separates the regular and SP controllers and hides unpainted tiles while the host prepares the skin. Regular panels retain 384 × 384 pixels, SP retains 256 × 456, and both keep the seam coverage from v0.4.7. The new HD layout has 462 widgets, down from 1,099 in v0.4.8.

The SDK tests compared all eight HD backgrounds byte for byte with upstream. The previews show simulated phone screens. The glyph and skin changes still need confirmation on PS5 hardware.

[Cartridge browser](docs/ps5/ps5-compat17-browser.png) · [Compat17 HD gameplay](docs/ps5/ps5-compat17-hd.png) · [Upstream library](docs/ps5/ps5-library.png) · [Upstream Settings](docs/ps5/ps5-settings.png) · [Upstream Game tools](docs/ps5/ps5-game-tools.png)

## Install or upgrade

1. Close GTA VI and back up `/data/fruitbasket/apps/digamma/`, especially `saves/` and `states/`.
2. Use the included `install-digamma.elf` with your existing PS5 ELF loader. For a manual install, copy just `app.elf`, `app.json` and `icon.bc7` from `data/fruitbasket/apps/digamma/` into the matching folder on the console. Keep the existing folders and settings. Choose one installation method.
3. Start one FruitBasket host before opening Digamma. For the matching HD wallpapers, use `FruitBasket-compat17-live-hd.elf` from this release in a fresh GTA VI session. The app installer does not update FruitBasket. If you already use upstream, keep that host.
4. Open Digamma in GTA VI. Select a system, a cartridge and **Play selected cartridge**. Release the cartridge buttons once as the game opens. You can keep R2 held.
5. To try an original test cartridge from the full ZIP, copy a file from `demos/` to the matching system folder under `roms/` and choose **Refresh**. The installer leaves these demos out of your library.

If you switch hosts, restart Digamma after the new host is running. If the version file is unavailable at startup, Digamma defaults to upstream. Fully close GTA VI when upgrading so it releases the previous layout.

### Checking startup

The first screen should show **Cartridge library** with six systems, even with no ROMs installed. With the new HD host, `/data/fruitbasket/phoned/version` should read `0.1-compat17-live-hd digamma-wallpaper`. Without the extra word, Digamma uses the older HD layout. Check the latest launch in `/data/fruitbasket/apps/digamma/digamma.log` for `Digamma 0.4.9, phone interface compat17 HD + wallpaper` (or `compat17 HD` or `compat17` on earlier hosts), `Compat17 library ready` and `screen delivered`. If the screen stays black, keep this log and `/data/fruitbasket/phoned/phoned.log` from that session. Leave your saves and settings in place.

Digamma recognizes `roms/GB/`, `roms/GBC/`, `roms/GBA/`, `roms/NES/`, `roms/SNES/` and `roms/Genesis/`, plus older flat libraries in `roms/`. The game runs at its cartridge rate and the phone displays up to 30 pictures per second.

## Compat17 controls and settings

- Highlight **Settings** beside **Refresh** and press **Cross**. Use **Up / Down** to select a row and **Left / Right** to change its value. Changes save automatically. Press **Circle** to return to the library.
- Hold **L1** until the guide appears. With the L1/R1 shoulders profile, hold **L2** instead. While the guide is visible, tap **Triangle** for Game tools or hold **Triangle** for fast-forward. Release Triangle to restore normal speed and audio. Triangle retains its regular cartridge action outside the guide.
- **Triangle** cancels a confirmation or resumes play in Game tools. **Circle** always goes back on compat17. This host does not send R3 or Circle to Digamma. The other cartridge buttons work as described below.
- Game tools show the selected slot and timestamp. This layout uses the available picture slots for gameplay and skins.

## Upstream controls

| Control | Action |
| --- | --- |
| D-pad | Move in the game. The emulator ignores both analog sticks. |
| Cross, Square | A, B in the standard profile. **Settings → Buttons** also offers Square and Triangle. |
| Circle | Another B button when a game opens. **L3 + R3** toggles Circle between B and Back. Release both sticks after switching. |
| Tap R3 | Pause and open **Game tools**. Press **Circle** there to leave for the previous page. |
| Hold R3 | Fast-forward at the chosen 2×, 4× or 8× target. Release for normal speed and sound. Actual speed depends on the game and core. |
| R2 | Reserved for GTA. Digamma ignores the trigger during gameplay, in Game tools and while waiting for button releases. |
| Tap L1, press R1 | Select (Mode on Genesis), Start. Hold L1 for the control guide, then press R1 to toggle mute. |
| L2, L3 | L and R on GBA and SNES, X and Y on Genesis. |
| Hold Select or Mode and click L3 | SNES Y or Genesis Z. You can release Select or Mode first and keep L3 held. |

With **Settings → Buttons → L1/R1 shoulders**, L1 and R1 handle the cartridge shoulders (Genesis X and Y). Tap L2 for Select or Mode and click L3 for Start. Hold L2 for the control guide, then press R1 to mute. L2 + L3 gives SNES Y or Genesis Z.

On upstream, the Circle lock applies to Digamma's Play page. Outside it, normal phone navigation returns. FruitBasket supplies button samples to the app. GTA retains control of analog movement, phone sounds and vibration.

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

## FruityMusic audio

This mode uses stock [FruityMusic 0.2.3](https://github.com/hadobedo/FruityMusic/releases/tag/v0.2.3) to play a live track from Digamma. FruityMusic handles its regular TV and DualSense output settings. These instructions cover upstream FruitBasket. On compat17, use this route only if your FruityMusic build supports that host.

1. In Digamma, open **Settings** and choose **Output · FruityMusic** and **Game audio · On**.
2. With Cyberduck, copy the [`setup/jellyfin.txt` template](setup/jellyfin.txt) into `/data/fruitymusic/`. FruityMusic has one Jellyfin source slot. If you already use it, back up your existing `jellyfin.txt` before using the template and restore it when you want to use your Jellyfin library again.
3. In FruityMusic, enable **Jellyfin** under **Library → Music sources**. Return to Library, choose **Refresh library**, and play **Digamma Live** under Songs.
4. In FruityMusic **Settings**, choose **On foot → Controller**, **TV**, or **TV + Controller**. Use **In a vehicle** to set the corresponding route while driving. Return to Digamma and start or resume your cartridge.

The stream runs only on the PS5's loopback interface. When gameplay is paused, muted, or the phone is hidden, the stream plays silence so FruityMusic can stay on the same track. Select a different track in FruityMusic to go back to your music.

## PS5 audio mode

**Output · PS5** tries the PS5's background music output and uses the main port if the background port rejects playback. If the Plexify rewrite accepts the local audio handoff and reports that it can play audio, Plexify can play the emulator audio while it holds your place in the music. Muting Digamma or putting the phone away releases playback.

On the tested PS5, AudioOut accepted nonzero PCM with zero output errors while GTA VI was running, but the direct routes were silent. `/data/fruitbasket/apps/digamma/digamma.log` records the selected route, AudioOut return codes, PCM frame counts, and peak sample level.

## Source and verification

Install Python 3, Pillow and NumPy. From the source folder, run `python build_ps5.py --sdk <PS5-SDK> --llvm <LLVM-bin> --fruitbasket <FruitBasket>` with the PS5 Payload SDK, the LLVM bin directory and a FruitBasket v0.2.9 checkout. The compat17 app SDK is included under `vendor/fruitbasket_compat17/`. The standard installer and manual files appear in `build/ps5/`.

Run `python tests/compat_layout_test.py`, `python tests/layout_test.py --fruitbasket <FruitBasket>` and `python tests/ps5_skins_test.py --fruitbasket <FruitBasket> --cc <clang>` for the phone layouts and artwork. On Windows with LLVM-MinGW in `build/toolchain/`, set `FRUITBASKET` to that same checkout. After building the PS5 app, run `python build_pc.py --test` to generate original test cartridges, then `python tests/ps5_player_test.py` to exercise the PS5 app with all four simulated interfaces (original compat17, older HD, updated HD and upstream), including a process restart and cross-host state restores. The PCM routing tests use `python tests/audio_test.py --cc <clang>`. The live stream test in `tests/fruitymusic_test.py` needs POSIX sockets.

The adapters use binjgb, mGBA, FCEUmm, LakeSnes and ClownMDEmu. See `vendor/` and `cores/` in the source archive for notices and revisions. The BC7 encoder is adapted from FruityFish. The PNG reader uses stb_image. The included skins use the supplied artwork. Third-party marks and artwork belong to their respective owners.
