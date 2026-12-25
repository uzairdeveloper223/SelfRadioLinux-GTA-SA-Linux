# Self Radio for GTA San Andreas (Proton, Linux & Windows Compatible)

A custom "Self Radio" player for Grand Theft Auto: San Andreas, built as a native CLEO 4 plugin. It is a port of [Self Radio for GTA V](https://github.com/uzairdeveloper223/SelfRadioLinux-GTA-V-Linux) to the San Andreas engine, with the same features, the same default hotkeys and the same INI layout.

MP3 and WAV files are decoded with **BASS 2.4** — the same `bass.dll` that already ships with San Andreas — and played straight to the default audio device. Nothing goes through Windows Media Foundation or the game's built-in user-track scanner, so it works the same on Windows and under Wine/Proton.

---

## Background and Motivation

San Andreas' own user-track radio was not designed with Wine/Proton in mind: it relies on Windows Media Foundation to decode your files and on the game scanning your music folder at startup. In a Proton prefix that usually ends in one of three ways — an endless scan, silence, or a crash while loading the world. The file-path handling has its own problems too, since Wine paths and unix file names don't always agree with what the game expects.

This mod skips all of that. The music folder isn't read until you actually open the radio menu, decoding happens inside BASS instead of WMF, and folders are listed one level at a time so a large library costs nothing until you browse into it.

---

## How It Works

| File | Purpose |
| :--- | :--- |
| `SelfRadioSA.cleo` | The plugin itself, loaded by CLEO from the `CLEO` folder. Registers custom opcode `2C10` and draws the on-screen menu and HUD. |
| `SelfRadioSA.cs` | A tiny CLEO script that calls `2C10` once per frame so the plugin ticks with the game. |
| `SelfRadioSA.ini` | Settings, hotkeys and last played state. |
| `SelfRadioSA.favorites` | Your favorites list, created the first time you star a track. |

The plugin is written for the 1.0 US `gta_sa.exe`. The menu and HUD are drawn with the game's own font and sprite code (no external UI library), hooked into the HUD draw call. Audio is decoded by BASS and fed through a small custom stream that applies the 3D car-audio panning and distance filtering, taps the spectrum and applies the volume.

---

## Features

- **Native BASS 2.4 Playback:** MP3 and WAV playback with seeking, pause/resume, position/duration and end-of-track handling. No WMF, no .NET, no NAudio.
- **Zero-Impact Startup (Lazy Loading):** Your music folders aren't touched at game start or while the world loads. Nothing is read until you open the radio menu.
- **Dynamic Nested Folder Browser:** Only the immediate contents of the folder you're viewing are listed. Subfolders appear as entries and are scanned only when you open them, and `.. (Back)` takes you up a level. A `[Favorites] Favorite Tracks` entry sits at the root. Tracks are marked `>` when playing and `*` when favorited.
- **Smart File Filtering:** Only `.mp3` and `.wav` files are listed. Everything else in your music folders is ignored.
- **Contextual Folder Playlists:** Next, Previous and Shuffle stay inside the folder (or favorites list, or search results) you started playback from.
- **Persistent State:** Volume, shuffle, theme, repeat mode, visualizer settings, hotkeys, the last folder you browsed and the last track you played are all remembered across restarts.
- **Cross-Platform Path Handling:** Forward and backward slashes are normalised, and `MusicDir` accepts relative paths, Windows paths or Linux paths from inside a Wine/Proton prefix.
- **Playback Style Selector:** Choose between *Vehicle-Only Playback* (music plays in vehicles and continues as 3D exterior audio when you step out) or *Play Everywhere* (music plays on foot as well).
- **3D Exterior Audio (Positional Sound Engine):** Step out of the car while a track is playing and the music keeps going from the car's position in the world — panned left/right relative to the camera and fading with distance (full volume within 3 m, fading out to silence at `MaxAudibleDistance`). Get back in and full stereo returns where you left off. Each vehicle remembers its own track and position.
- **Live Distance HUD & Audible Range:** While audio is coming from an exterior vehicle, the HUD shows `XXm FROM THE CAR`, or `OUT OF RANGE` once you're past the limit. `MaxAudibleDistance` defaults to 60.
- **Auto-Play on Vehicle Entry:** Optionally starts playing as soon as you get into any vehicle.
- **In-Game Search:** Pick the `Search: ...` row and type a filter directly (a–z, 0–9 and space, Backspace to delete, Enter to search or clear). The first search scans the whole library once and caches the result; after that it's instant. With a filter active the row reads `Search: "<filter>" [Clear]`.
- **Visual Progress Bar HUD:** Now-playing title, progress bar with elapsed and total time, volume bar, status line and distance readout. It fades out a few seconds after the last action.
- **Unified Visual Themes:** Five accent colours — Blue, Green, Red, Orange and Purple — applied to the volume bar, progress bar, visualizer, status text and menu accents.
- **Dynamic Speed Volume Scaling:** Optionally raises the volume as your vehicle speeds up, up to +0.2 at high speed, to make up for engine and wind noise.
- **Strict Smart Radio Override:** With *Auto-Turn Off Radio* on, the game's radio is switched off while you're in a vehicle and you can't turn it back on while the mod is driving the audio.
- **Auto-Pause on Focus Loss & Pause Menu:** Music pauses when you open the pause menu or Alt-Tab away, and resumes from the same spot when you come back. A small watchdog thread keeps this working between script ticks.
- **Repeat Modes:** Off, Repeat One and Repeat All. With Repeat Off, finishing a track moves to the next one in the playlist; the last track ends playback.
- **Track Metadata Display:** Reads ID3v2.3/v2.4 and ID3v1 tags and shows `Artist - Title` in the menu and HUD, falling back to the file name when there are no tags. Text is converted to the bytes the game font can display.
- **Favorites System:** Star or unstar the current track with `N` or from the menu. Favorites are saved to `SelfRadioSA.favorites` and can be played as their own playlist.
- **Spectrum Visualizer:** A 14-bar spectrum driven by a live FFT of the audio being played, with smooth bar movement. Toggle it with `M` or from the settings menu.
- **Visualizer Position Selector:** Above HUD, Below HUD, Top Center, Bottom Center, Left Side or Right Side.
- **Visualizer Always Visible:** Keeps the visualizer on screen the whole time music is playing, even after the rest of the HUD fades out.
- **Distance-Based Low-Pass Filter:** As you walk away from the car, high frequencies roll off through a low-pass filter, so the stereo gets muffled with distance instead of just quieter. It opens from 500 Hz up to 22 kHz as you get closer.

---

## Screenshots

### Radio Menu

<p align="center">
  <img src="assets/s1.png" width="800"/>
</p>

### Menu and Now-Playing HUD

<p align="center">
  <img src="assets/s2.png" width="800"/>
</p>

---

## Prerequisites

- **Grand Theft Auto: San Andreas 1.0 US** (PC). The plugin is built for the 1.0 US executable.
- **CLEO 4.4.x** (`CLEO.asi` in the game folder and a `CLEO` folder next to it).
- `bass.dll`, which already comes with San Andreas in the game folder. No extra DLLs are needed.

---

## Installation

1. Copy these three files into your `CLEO` folder (for example `GTA-San-Andreas/CLEO/`):
   - `SelfRadioSA.cleo`
   - `SelfRadioSA.cs`
   - `SelfRadioSA.ini`
2. Put your `.mp3` and `.wav` files in `GTA-San-Andreas/CLEO/Self Radio Music/`. Subfolders are fine, and you can point `MusicDir` in the INI anywhere else.
3. Launch the game and press **J** to open the radio menu.

### Music Folder (`MusicDir`)

`MusicDir` in `[Settings]` can be written three ways:

| Form | Example | Meaning |
| :--- | :--- | :--- |
| Relative | `Self Radio Music` | Relative to the `CLEO` folder (the default) |
| Linux/Proton path | `/home/you/Music/Songs` | Mapped into the Wine/Proton prefix as `Z:\home\you\Music\Songs` |
| Windows path | `D:/Music/Songs` | Used as written |

If `MusicDir` is empty or the folder doesn't exist, `CLEO/Self Radio Music` is used.

### If Something Doesn't Work

- Check `cleo.log` in your game folder. You should see `Loading plugin cleo/SelfRadioSA.cleo` and later `Loading custom script SelfRadioSA.cs...`. If either line is missing, the files aren't in the `CLEO` folder where CLEO looks for them.
- If the game crashes the moment the script loads, another CLEO mod may already be using opcode `2C10`. CLEO gives an opcode to whichever plugin registers it first.
- If the menu opens but there are no tracks, check that `MusicDir` points at a folder that actually exists from inside the prefix, and that your files are `.mp3` or `.wav`.

---

## Default Controls

Every hotkey can be changed in the `[Keys]` section of `SelfRadioSA.ini`. Names follow `System.Windows.Forms.Keys` (for example `J`, `Oemplus`, `Oemcomma`, `F5`, `NumPad0`, or a decimal virtual-key code). Set a key to `None` to disable it.

| Action | Default key |
| :--- | :--- |
| Open / close radio menu | `J` |
| Pause / resume track | `O` |
| Next track | `K` |
| Previous track | `I` |
| Volume up (+0.05) | `=` |
| Volume down (-0.05) | `-` |
| Toggle shuffle | `;` |
| Seek forward 5 seconds | `.` |
| Seek backward 5 seconds | `,` |
| Cycle repeat mode | `B` |
| Toggle favorite (current track) | `N` |
| Toggle spectrum visualizer | `M` |

Inside the menu: **Up/Down** move (hold to repeat), **Enter** opens an entry or toggles a setting, **Left/Right** change list settings, **Backspace** goes back (clearing an active search filter first), **Esc** closes the menu.

Hotkeys are ignored while the pause menu is open, while the game window isn't focused, and while you're typing in the search box.

---

## Settings Menu

| # | Row | Type |
| :--- | :--- | :--- |
| 1 | Auto-Turn Off Radio | checkbox |
| 2 | Show Bottom HUD | checkbox |
| 3 | Shuffle Tracks | checkbox |
| 4 | Pause on Focus Loss / Pause Menu | checkbox |
| 5 | Show Progress Bar | checkbox |
| 6 | Speed Auto-Volume | checkbox |
| 7 | Vehicle-Only Playback | checkbox |
| 8 | Auto-Play Music in Vehicle | checkbox |
| 9 | 3D Exterior Audio | checkbox |
| 10 | Show Spectrum Visualizer | checkbox |
| 11 | Visualizer Always Visible | checkbox |
| 12 | Visualizer Position | list |
| 13 | Distance Low-Pass Filter | checkbox |
| 14 | HUD Theme | list |
| 15 | Repeat Mode | list |
| 16 | Credits / Author | action |

Changes are saved to the INI as soon as you make them.

---

## INI Reference

`SelfRadioSA.ini` is rewritten in full whenever a setting changes or the menu closes, so comments inside it are not kept. Unknown keys and invalid values are ignored.

### `[Settings]`

| Key | Default | Notes |
| :--- | :--- | :--- |
| `MusicDir` | `Self Radio Music` | See *Music Folder* above |
| `Volume` | `0.8` | 0.0 – 1.0 |
| `Shuffle` | `0` | |
| `ShowHud` | `1` | Show the bottom HUD |
| `AutoRadioOff` | `1` | Turn the game radio off in vehicles |
| `PauseOnFocus` | `1` | Pause in the pause menu / when unfocused |
| `ShowProgress` | `1` | |
| `SpeedVolume` | `0` | Speed-dependent volume boost |
| `VehicleOnly` | `1` | `0` plays everywhere, on foot included |
| `AutoPlayInVehicle` | `1` | |
| `PositionalAudio` | `1` | 3D exterior audio |
| `MaxAudibleDistance` | `60` | Values of 3 or below, or invalid ones, fall back to 4 |
| `ThemeIndex` | `0` | 0 Blue, 1 Green, 2 Red, 3 Orange, 4 Purple |
| `CurrentIndex` | `0` | Index in the current playlist |
| `RepeatMode` | `2` | 0 Off, 1 Repeat One, 2 Repeat All |
| `ShowVisualizer` | `1` | |
| `VisualizerPosition` | `0` | 0 Above HUD, 1 Below HUD, 2 Top Center, 3 Bottom Center, 4 Left Side, 5 Right Side |
| `VisualizerAlwaysVisible` | `1` | |
| `LowPassFilter` | `1` | |
| `LastDirectory` | `Self Radio Music` | Kept by the mod |
| `LastTrackPath` | (empty) | Kept by the mod |

### `[Keys]`

Unknown key names keep their default.

| Key | Default | Key | Default |
| :--- | :--- | :--- | :--- |
| `KeyMenu` | `J` | `KeySeekForward` | `OemPeriod` |
| `KeyPause` | `O` | `KeySeekBackward` | `Oemcomma` |
| `KeyNext` | `K` | `KeyRepeat` | `B` |
| `KeyPrev` | `I` | `KeyFavorite` | `N` |
| `KeyVolUp` | `Oemplus` | `KeyVisualizer` | `M` |
| `KeyVolDown` | `OemMinus` | | |
| `KeyShuffle` | `OemSemicolon` | | |

---

## Notes on the San Andreas Port

The behaviour follows the GTA V version, but a few things work differently because this is a different engine:

- **Audio:** NAudio is replaced by BASS 2.4. The positional mixing, FFT bars, smoothing, panning, low-pass curve and speed-volume formula are the same as the V version.
- **UI:** NativeUI and GTA V natives don't exist here, so the menu and HUD are drawn with San Andreas' own font and sprite code. The layout, row order, labels, colours and status messages match the original.
- **Search:** There is no on-screen keyboard, so you type the filter directly.
- **Radio override:** San Andreas doesn't have GTA V's station-skip behaviour. Instead the mod sets the radio manager to the game's internal "radio off" station while you're in a vehicle.
- **State saving:** `VisualizerAlwaysVisible` is now actually written to the INI (the V version documented it but never saved it), and key/toggle hotkeys save the INI immediately.
- **Seeking:** Seeking past the end of a track lands 50 ms before the end, because BASS won't seek to the exact end of a stream.
- **Missing files:** If a track that was playing in a vehicle has been moved or deleted, the mod falls back to your auto-play track, and then stops cleanly instead of erroring out.

---

## Building from Source

You'll need a 32-bit (`i686`) mingw-w64 cross compiler (llvm-mingw or GCC), Java 8+ and a checkout of the CLEO SCM compiler (expected at `../model/cleo-compiler`; override with `COMPILER_DIR=/path/to/cleo-compiler`).

```bash
MINGW_BIN=/path/to/llvm-mingw/bin ./build.sh
```

This produces both `SelfRadioSA.cleo` and `SelfRadioSA.cs` in this folder. The plugin links only against `msvcrt`, `KERNEL32` and `USER32`, and loads `bass.dll` at runtime. The ticker script is compiled from `scripts/SelfRadioSA.txt` using `scripts/opcodes.ini`.

Source layout:

| Path | Contents |
| :--- | :--- |
| `src/main.cpp` | `DllMain`, opcode `2C10` registration, plugin directory |
| `src/radio.cpp/.h` | Controller: tick order, input, menu, settings, playback, vehicles, positional audio, radio-off, INI persistence |
| `src/ui_win.cpp`, `src/ui.h` | Overlay rendering (menu, HUD, visualizer) and the HUD draw hook |
| `src/radio_player.cpp/.h`, `src/bass_api.*` | BASS binding, decode stream, custom playback stream, seek/position/length |
| `src/dsp.cpp/.h` | Downmix, pan, gain, low-pass, spectrum tap |
| `src/spectrum.cpp/.h` | FFT, 14 visualizer bins, bar smoothing |
| `src/id3.cpp/.h`, `src/library.cpp/.h` | Tag reading, folder listing, display names, favorites |
| `src/strings.cpp/.h`, `src/config.cpp/.h`, `src/keys.cpp/.h` | Path/text helpers, INI, key names |
| `src/platform_win.cpp`, `src/platform_posix.cpp` | OS layer for the game build and for the Linux-side checks |
| `src/cleo.h` | CLEO 4.4 declarations |

There are also some checks under `tests/` covering the DSP, ID3 parsing, INI handling and the BASS player (the latter runs under Wine against the game's `bass.dll`):

```bash
./tests/run_host_tests.sh
./tests/run_wine_harness.sh
```

---

## Contributions

Contributions, improvements, bug fixes and feature suggestions are welcome.

If you'd like to contribute:
1. Fork the repository
2. Create a new feature or fix branch
3. Commit your changes
4. Open a pull request

Please try to follow the existing code style and keep commits clear and organized.

---

## Issue Reporting

Feel free to report bugs, crashes, compatibility problems or feature requests through the GitHub Issues page.

When reporting an issue, include:
- Your operating system and distribution
- GTA San Andreas version (this mod targets 1.0 US)
- CLEO version
- Proton/Wine version (if applicable)
- Steps to reproduce the issue
- Any crash logs or `cleo.log` output

---

## Developer and Contact

- **Author:** Uzair Mughal
- **Website:** [uzair.is-a.dev](https://uzair.is-a.dev)
- **GitHub:** [uzairdeveloper223](https://github.com/uzairdeveloper223)
- **Email:** contact@uzair.is-a.dev

---

## Credits

- Developed by **Uzair Mughal**
- Ported from [Self Radio for GTA V](https://github.com/uzairdeveloper223/SelfRadioLinux-GTA-V-Linux)
- **BASS** 2.4 audio library by Ian Luck (un4seen developments), as shipped with San Andreas
- **CLEO Library** 4.4 by Seemann and contributors

---

## License

This project is licensed under the MIT License. See the [LICENSE](LICENSE) file for details.

---

## Disclaimer

Please read [DISCLAIMER.md](DISCLAIMER.md) before using this project. For single-player use only.
