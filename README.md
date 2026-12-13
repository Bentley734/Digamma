# Digamma

Digamma runs Game Boy, Game Boy Color, Game Boy Advance, NES, Super Nintendo, and Genesis cartridges on the GTA VI phone. It uses the live picture and DualSense APIs in [official FruitBasket](https://github.com/hadobedo/FruitBasket) 0.2.5 or later.

## Install

1. Close GTA VI. Run the release's `install-digamma.elf` with your PS5 ELF loader. For a manual install, build from source and use Cyberduck to copy `app.elf`, `app.json`, and `icon.bc7` from `build/ps5/` to `/data/fruitbasket/apps/digamma/`. Keep any ROMs, saves, and settings already there.
2. Load official FruitBasket 0.2.5 or later and start GTA VI. Open Digamma, pick a system and a cartridge, then release the controller buttons once on the Play page.
3. Hold **L1** for controls. While holding it, press **R1** to toggle game audio. Circle is a game button, so press **L1 + R3** to leave the game. Choose **Resume Game** on the start screen to continue the loaded cartridge.

The app recognizes organized ROMs under `roms/GB/`, `roms/GBC/`, `roms/GBA/`, `roms/NES/`, `roms/SNES/`, and `roms/Genesis/`, and also recognizes older flat libraries in `roms/`. Battery saves remain in `saves/`. Open **Settings** from the cartridge library to change the theme, scaling, video sampling, button mapping, or game audio. The emulators run at the cartridge rate and send pictures at up to 30 FPS.

## Phone audio

On [FruitBasket 0.2.8](https://github.com/hadobedo/FruitBasket) or later, **Settings → Output · Phone** plays game audio through the TV and DualSense speaker. Set the TV and controller volume and the controller delay in **FruitBasket → Credits & Settings → App audio**.

Digamma keeps your saved output. If you haven't picked one, it uses **Phone** when available and **PS5** otherwise.

## FruityMusic audio

This mode uses stock [FruityMusic 0.2.3](https://github.com/hadobedo/FruityMusic/releases/tag/v0.2.3) to play a live track from Digamma. FruityMusic handles its regular TV and DualSense output settings. Both apps run on official FruitBasket 0.2.5 or later.

1. In Digamma, open **Settings** and choose **Output · FruityMusic** and **Game audio · On**.
2. With Cyberduck, copy the [`setup/jellyfin.txt` template](setup/jellyfin.txt) into `/data/fruitymusic/`. FruityMusic has one Jellyfin source slot. If you already use it, back up your existing `jellyfin.txt` before using the template and restore it when you want to use your Jellyfin library again.
3. In FruityMusic, enable **Jellyfin** under **Library → Music sources**. Return to Library, choose **Refresh library**, and play **Digamma Live** under Songs.
4. In FruityMusic **Settings**, choose **On foot → Controller**, **TV**, or **TV + Controller**. Use **In a vehicle** to set the corresponding route while driving. Return to Digamma and start or resume your cartridge.

The stream runs only on the PS5's loopback interface. When gameplay is paused, muted, or the phone is hidden, the stream plays silence so FruityMusic can stay on the same track. Select a different track in FruityMusic to go back to your music.

## PS5 audio mode

**Output · PS5** tries the PS5's background music output and uses the main port if the background port rejects playback. If the Plexify rewrite accepts the local audio handoff and reports that it can play audio, Plexify can play the emulator audio while it holds your place in the music. Muting Digamma or putting the phone away releases playback.

On the tested PS5, AudioOut accepted nonzero PCM with zero output errors while GTA VI was running, but the direct routes were silent. `/data/fruitbasket/apps/digamma/digamma.log` records the selected route, AudioOut return codes, PCM frame counts, and peak sample level.

## Source

Install Python 3 and Pillow. Run `build_ps5.py` with `--sdk`, `--llvm`, and `--fruitbasket` pointing to the PS5 Payload SDK, the LLVM bin directory, and the official FruitBasket source (0.2.5 or later). The build writes the standard FruitBasket installer and manual-install files to `build/ps5/`.

The emulator adapters are based on binjgb, mGBA, FCEUmm, LakeSnes and ClownMDEmu. Their original notices and revisions are in `vendor/` and `cores/`. The BC7 encoder is adapted from FruityFish.
