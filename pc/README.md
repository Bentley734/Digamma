# Digamma for Windows

Digamma runs on the 3D phone through VODKA's native mod loader. You can also run `Digamma.exe` on its own. Both use the same library and preferences. Close the desktop player before opening Digamma in VODKA. One player at a time can write to the library.

## Play

1. Put extracted cartridges in the folders under `%LOCALAPPDATA%\VODKA\mods\Digamma\roms`. For a portable VODKA installation use the equivalent path beside `vodka.exe`.
2. Launch VODKA with native mods enabled. Open the phone in gameplay and select **Digamma**, or press **F11** with the phone open. Press **R** to refresh after adding games.
3. Select a system, choose a cartridge and release the buttons. Tap **LT** while locked or press **F2** for Game tools. Hold **R3** for fast-forward. **RT / R2** stays with GTA. Hold **F1** for controls. **Backspace** returns to the library. **Esc** closes the app.

The Windows build targets VODKA 0.7.0 and game 1.0.2.1. It uses the [larp-phone-mod renderer](https://github.com/aaddrruuss/larp-phone-mod/tree/4406d43eea249800cb8f4a37fd61f701cab47ef3). No FruitBasket, VISE, ViceHook, WebView2, RetroArch application or external audio app is required for Digamma. If the icon is missing, check the VODKA mod list, reopen the phone, and check `digamma.log` beside `vodka.exe`. Unsupported game builds leave the phone integration off. Avoid running another mod that replaces the same phone screen.

## Library

| Folder | Extensions | Preferred Windows core | Built-in fallback |
| --- | --- | --- | --- |
| GB | .gb | SameBoy | binjgb |
| GBC | .gbc | SameBoy | binjgb |
| GBA | .gba | mGBA | mGBA |
| NES | .nes | Mesen | FCEUmm |
| SNES | .sfc, .smc | bsnes | LakeSnes |
| Genesis | .md, .bin, .gen | Genesis Plus GX | ClownMDEmu |

Flat collections directly under `roms` work too. Organized copies take precedence. The index holds 256 cartridges. The limit per file is 32 MiB. Use separate, uncompressed game files. For optional firmware use `system` beside the player.

Under **Settings → Cores**, Preferred uses the matching Windows x64 libretro DLL in `cores`. If a DLL is absent Digamma uses its built-in equivalent. A failed load reports an error so you can correct it or explicitly select Built-in. Changing backends closes the loaded game.

### Appearance

Open **Settings → Menu style** and press left or right on the D-pad or keyboard to preview each style. You can also press **A** or **Enter** to cycle forward. Changes save automatically and apply to the library, settings, game lists and pause screen in both players.

| Menu style | Appearance |
| --- | --- |
| iPhone | Light grouped lists, colorful icons and a blue selection. This is the default. |
| iPhone Dark | Black background, charcoal groups, colorful icons and blue selection |
| Liquid Glass | Translucent controls with curved highlights over a blue and teal background |
| Liquid Glass Dark | Midnight background, violet and cyan reflections and a pale lavender selection |
| Golden Hour | Blue, lavender and gold sky with palm silhouettes, cream panels and a plum selection |
| Vice Pink | Magenta and pink sky with palm silhouettes, deep purple panels and a blush selection |
| Golden Hour Dark | Midnight blue sky, a gold crescent moon, navy panels and an amber selection |
| Vice Pink Dark | Plum sky, a pink crescent moon, near-black panels and a bright pink selection |

In **Settings → Game skin**, press left or right to cycle through the skins. The center preview shows your selection. It saves automatically across both players and all six systems, independently of the menu style. The original translucent skin is now named Atomic Pink. It keeps its saved slot. Atomic Purple is a separate PNG.

Plain centers the game on the full screen. Rayquaza SP has a 660×440 display inside the green frame. The other included designs have an 864×778 gameplay area above the controls. Digamma renders the artwork at the phone's 864×1536 resolution.

Choose **Scale → Fit** to fill the SP display with GBA games. Narrower games keep their proportions with black bars on the sides. **Integer** uses whole pixel multiples, so a GBA game appears at 480×320 inside the SP screen. Neither setting changes the artwork or controller mappings. Native video follows cartridge timing. The 30 FPS option limits display updates while emulation continues at cartridge speed.

### Adding PNG skins

1. Copy a PNG into `%LOCALAPPDATA%\VODKA\mods\Digamma\skins` or the `skins` folder beside your standalone `Digamma.exe`. Use a descriptive filename such as `Emerald.png`. No configuration file or naming prefix is needed.
2. Open **Settings → Game skin**. Digamma checks the folder on entry and about once a second while Settings is open. **R** on the keyboard or **Y** on the controller refreshes the list immediately.
3. Browse past the eight built-in options. The PNGs follow in alphabetical order. The nine supplied files can be moved out of this folder to hide them. Adding files keeps your current choice. If you remove or rename the selected file, Digamma falls back to Pocket Black.

Use the included portrait PNGs as templates. Lower control panels need black or transparent space above the artwork. For full GBA SP shells, follow the Rayquaza SP layout with a clear black screen, or use a large rectangular transparent screen opening that crosses the center of the image. Digamma measures the artwork and fits gameplay inside the opening. The button artwork is decorative.

Digamma scans the top level of the folder for up to 248 PNGs. Each file must be at most 32 MiB, with 32–8192 pixels per side and at most 16 megapixels. Unreadable or unsupported images are skipped. If a copy was still in progress, press **R** or **Y** after it finishes.

### Game tools

Tap **LT** while locked or press **F2** to pause the cartridge and open Game tools. Use the D-pad or arrow keys to move. **B** or **Backspace** cancels a confirmation or returns to play.

| Feature | How to use it |
| --- | --- |
| Save states | Choose slot 1, 2 or 3. Press **X** on the controller or **S** on the keyboard. Press again to confirm replacing an existing save. Each slot shows a screenshot and local time. |
| Load a state | Select a slot and press **A** or **Enter** twice. Release the buttons to resume. |
| Quick Resume | From the first row of the library, press **Up** and choose **Quick Resume** to continue the most recent game, even after restarting. To resume another cartridge, open it and load its Quick Resume slot in Game tools. |
| Volume | Press left or right for 5% steps. Press **A** or **Enter** to mute or restore the last level. Only Digamma's sound changes. |
| Fast-forward | Set 2×, 4× or 8×. During play, hold **R3** (click the right stick) or **Tab**. Release to return to normal speed and sound. Actual speed depends on the hardware and core. |

Volume and fast-forward speed also appear in **Settings**. Both players remember these settings. A quick R3 tap only goes back when shortcuts are on. Releasing a long press resumes normal speed in either profile.

### Saves

Each cartridge has a separate automatic slot. Digamma updates it about every 30 seconds of play, when you leave gameplay or hide the app, and on normal player shutdown. A forced exit can lose recent progress. The three manual slots stay untouched. During the same session the library's Quick Resume entry returns directly to the loaded game.

The `states` folder beside the player holds the slots and last-game index. States depend on the cartridge filename, contents, library location and compatible core version. Keep the same ROM and core to load them. If you change cores, return to the original core for its slots. Use states from your own installation and keep regular in-game saves too.

Save in the emulated game first. Digamma checks exposed battery RAM every five seconds, when you leave gameplay and on focus loss. Preferred cores use `saves/<filename>.srm` and an optional `.rtc`. Built-in cores retain Digamma's original `saves/<filename>.sav` format. The two sets are independent.

Digamma preserves the battery RAM that cores expose when loading an older state. bsnes manages its own `saves/<stem>.srm` and loading an older state can also rewind its internal save. Return to the library or close the phone app before quitting VODKA to flush it. bsnes cannot report every filesystem error to the player. Avoid identical SNES stems and keep backups of important saves.

Genesis Plus GX resets the controller bank during a restore. Software that sets it only at startup can read the wrong buttons afterward. Use the built-in Genesis core for those cartridges.

### Controls

**Each game starts with the controller locked to the emulator.** Use the two center buttons for Start and Select. B stays in the game. Click both sticks together **(L3 + R3)** and release both to restore the shortcut profile. Click both sticks again to lock. Release any held shoulder buttons before using their new assignments. Keyboard shortcuts and the optional A/B swap work in both profiles.

| Action | Keyboard | Locked | Shortcuts on |
| --- | --- | --- | --- |
| Move | Arrows | D-pad | D-pad |
| A / B | Z / X | A / B | A / B |
| Start | Enter | Start / Menu | Start / Menu or RB |
| Select or Genesis Mode | Shift | Select / View | Select / View |
| GBA or SNES L / R | Q / W | LB / RB | LB / LT |
| SNES X / Y | A / S | X / Y | X / Y |
| Genesis C | A | RB | X |
| Genesis X / Y / Z | Q / W / S | X / Y / LB | LB / LT / Y |
| Switch controller profile | — | L3 + R3 | L3 + R3 |
| Back from gameplay | Backspace | — | Tap R3 |
| Pause and show controls | Hold F1 | — | Hold L3 |
| Open Game tools | F2 | LT | Use F2 |
| Fast-forward | Hold Tab | Hold R3 | Hold R3 |
| Toggle sound | M | — | Hold L3 and press LT |
| Close | Esc | — | — |

In menus, use the D-pad or arrows to navigate and change pages. **A** or **Enter** opens an item. **Y** or **R** refreshes the library or skins. **B** or **Backspace** goes back one level and closes Digamma from the main menu.

**Settings → GTA sticks** is off by default. Turn it on to walk with the left stick and control the camera with the right stick in GTA VI while the controller is locked to Digamma. The setting saves automatically and applies when you start or resume a cartridge in VODKA. In both modes, the D-pad controls the cartridge and the emulator ignores analog movement.

**RT / R2 stays with GTA VI** in either profile and with either GTA sticks setting. It keeps its analog range. You can keep accelerating while opening Game tools or switching profiles. On a profile change, SDL may briefly reset a held trigger until the controller sends another sample.

During locked play, Digamma keeps Xbox and standard SDL3 buttons, stick clicks and the left trigger from activating the phone. It stops pending controller vibration when the lock starts. The emulator still receives its controls through XInput and plays game audio normally. To restore phone input and feedback, press **L3 + R3** and release the buttons and the left trigger, or leave Digamma. Your system controller settings stay unchanged.

PlayStation button names assume a controller mapped to XInput. Native DualSense input is unverified. Windows audio goes to the default playback device. Set the optional `DIGAMMA_KEY` environment variable to a function key before starting VODKA to override F11. Avoid VODKA's existing shortcuts.

## Install or update from source

Use Python 3.10+ with Pillow, Git, LLVM-MinGW UCRT x64, and stable Rust for `x86_64-pc-windows-msvc` with Visual Studio C++ Build Tools. The tested compilers are LLVM-MinGW 20261202 and Rust 1.100.1. Extract LLVM-MinGW under `build/toolchain`, add its bin to PATH or supply `--llvm <directory>`.

Run these commands from the repository root in PowerShell. The optional core downloader checks SHA-256 against the tested DLLs. If the nightlies rotate, use `--archives <folder>` with the matching ZIPs.

```powershell
python pc/fetch_cores.py
python build_pc.py
python build_pc.py --test
python -m pc.vodka.build --test
.\pc\install.ps1 -WhatIf
.\pc\install.ps1
```

The full build fetches the pinned GPL renderer and its locked Cargo dependencies. For just the desktop player run `python build_pc.py --desktop` without Rust. Build outputs are `build/pc/Digamma.dll` and `build/pc/Digamma/`. Install those two items only. For a custom installation pass `-Destination 'D:\VODKA\mods'`. The installer refuses differing files unless you pass `-Update`, which backs up replaced files. It never copies ROMs, saves or preferences. To disable the mod, close the game and disable Digamma in VODKA's Mods tab. Keep the Digamma subfolder for its library and desktop player.

### Verification

Set `$env:DIGAMMA_TEST_SDL = "$env:LOCALAPPDATA\VODKA\SDL3.dll"` before `python build_pc.py --test` to include an isolated virtual controller test. It checks both GTA sticks settings, custom axis mappings, buttons, D-pad diagonals, triggers and vibration during lock, through reconnection and after release.

The player suite generates original test cartridges under `build/pc/tests/roms` and checks the library, menus, installed cores, input, pixels, audio, preferences and saves with isolated data. It checks state integrity, restoring after restart, speed controls and volume. Captured PNG frames are under `build/pc/tests`. The renderer tests work without launching the game. For local compatibility checks, set the following variables before the renderer test. Use the Agility setting only with a compatible 1.620 runtime.

```powershell
$env:LARP_EXE = "$env:LOCALAPPDATA\VODKA\vodka.exe"
$env:DIGAMMA_TEST_IMAGE = "$env:APPDATA\app.skuza.vodka\cache\images\larp-image-b99f876b74d4a77f.dll"
$env:DIGAMMA_TEST_AGILITY = "$env:LOCALAPPDATA\VODKA\D3D12"
$env:DIGAMMA_TEST_GPU = "1"
python -m pc.vodka.build --test
```

The tests check the native player and Direct3D texture, including the enhanced barrier path on supported devices. They do not exercise gameplay in VODKA. For a live check, open the tile, start a game, verify that input stays on the phone, hide it, reopen it and confirm that audio and gameplay resume. Verify a battery save after a restart.
