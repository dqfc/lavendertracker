# Lavender Tracker

A music tracker in the tradition of Impulse Tracker, Schism Tracker and OpenMPT, made for people who have never used one. You write music by filling in a grid. The program explains every part of itself while you work.

![The pattern editor playing the demo song](docs/pattern.png)

## Download

Ready-made versions for Windows and Linux are on [the website](https://dqfc.github.io/lavendertracker/#download), which also has the manual, and on the [releases page](https://github.com/dqfc/lavendertracker/releases).

- **Windows 10 and 11:** download the installer, which ends in `-setup.exe`, and start it. Or extract the whole `.zip` file and start `lavendertracker.exe`, which needs no installation.
- **Ubuntu, Debian, Linux Mint and similar:** use the commands below. It needs Ubuntu 22.04, Debian 12 or newer.
- **Any other Linux:** download the `.AppImage` file, make it executable and start it.

On Ubuntu and Debian, these commands add [our package repository](https://github.com/dqfc/apt), so that new versions arrive with your system updates:

```bash
sudo wget -O /etc/apt/keyrings/dqfc.gpg https://dqfc.github.io/apt/dqfc.gpg
```

```bash
echo "deb [signed-by=/etc/apt/keyrings/dqfc.gpg arch=amd64] https://dqfc.github.io/apt stable main" | sudo tee /etc/apt/sources.list.d/dqfc.list
```

```bash
sudo apt update
```

```bash
sudo apt install lavendertracker
```

Without the repository, download the `.deb` file and run `sudo apt install ./lavendertracker_*.deb` in its folder.

## Build it yourself

You need a C++17 compiler, CMake 3.16 or newer, Qt (5.15 or 6) and SDL2.

### Linux

On Ubuntu or Debian:

```bash
sudo apt install build-essential cmake qtbase5-dev libsdl2-dev
```

Then, in this folder:

```bash
cmake -B build
```

```bash
cmake --build build -j4
```

```bash
./build/lavendertracker
```

To add it to your applications menu:

```bash
sudo cmake --install build
```

Or make a `.deb` file of it:

```bash
cd build && cpack -G DEB
```

### Windows

You need Visual Studio 2022 with the C++ tools, and Qt 6 for MSVC. SDL2 is downloaded and built in by the first command. Change the path to where your Qt is:

```bash
cmake -B build -A x64 -DLAVENDER_FETCH_SDL=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
```

```bash
cmake --build build --config Release
```

To start the program outside of Qt Creator, run Qt's `windeployqt` on `build/Release/lavendertracker.exe` once. It puts the Qt files next to it.

To make the installer, you need [NSIS](https://nsis.sourceforge.io). Give it the folder with the finished program, including the Qt files:

```bash
cmake -DFOLDER=LavenderTracker-1.1.0-windows-x64 -DVERSION=1.1.0 -P packaging/installer.cmake
```

## New to trackers?

Start the program and choose **Take the guided tour**. It builds a first beat with you in about five minutes, and notices by itself when you have done each step. After that, help is always near:

- **The Helper** on the right says in plain English what the cell under the cursor does. For example, D04 is shown as "Slides the volume down by 4 on every tick: 20 per row, out of 64".
- **Point at anything** and the Helper and a tooltip explain it, with its shortcut.
- **Enter** in the pattern opens a list of all effects, with explanations, sliders and a Listen button. Nobody has to learn hexadecimal codes.
- **F1** opens the manual: 20 pages, from "What is a tracker?" to recipes and a glossary.
- **Ctrl+F** finds commands, effects, sounds and manual pages by what you type.
- **File, Open demo songs** lists 18 finished songs to listen to and take apart. The first has notes on how it was made.

## Keys

The keys follow a few rules, so there is little to memorise.

| Key | What it does |
|---|---|
| Space | Play this pattern, or stop |
| Ctrl+Space | Play the whole song |
| Shift+Space | Play from the cursor |
| Z S X D C V ... and Q 2 W 3 E R ... | The piano: lower and upper octave |
| 1, Shift+1 | Note off, note cut |
| Enter | Choose an effect |
| Tab, Shift+Tab | Next and previous channel |
| Shift + movement | Select |
| Alt+Up, Alt+Down | Raise or lower the note or value |
| Alt+0 to Alt+9 | Set the step |
| [ and ] | Octave down and up |
| F1, F2 to F5 | Manual, and the four pages in the order of the tabs |
| Ctrl+Z, C, X, V, S, O, N | As in every other program |

Every key can be changed under **Help, Change shortcuts**. There you can also switch to a **Classic tracker** set, with keys like those of Impulse Tracker and Schism Tracker. The tooltips and the manual always show the keys you have set.

## What it can do

- Up to 64 channels, patterns of up to 256 rows, undo for everything
- The Impulse Tracker effects, envelopes, filters, new note actions and volume column
- A library of 72 ready-made sounds, from chiptune waves to a real grand piano, and an editor for your own recordings
- Opens .it, .xm, .s3m and .mod. Saves .lavender and .it
- Exports WAV files: the whole song, or stems with one file for each channel, each instrument or any group of them
- Dark and light colours, and safety copies in case of a crash

It does not support plug-ins (VST), MIDI, or saving as .xm, .s3m or .mod. In old MOD, XM and S3M songs, a few unusual effects sound slightly different from the original programs.

## For developers

| Folder | Contents |
|---|---|
| `src/core` | The song, the effect catalogue, sample tools, built-in sounds |
| `src/engine` | The player (turns a song into sound) and the audio output |
| `src/io` | Reading and writing files, and the built-in recordings |
| `src/app` | The window |
| `resources/manual` | The manual, one Markdown file per page |
| `resources/sounds` | The recorded sounds, and [where they come from](resources/sounds/CREDITS.md) |
| `resources/songs` | Demo songs by other musicians, and [who made them](resources/songs/CREDITS.md) |
| `tools/prepare_sounds.py` | Makes those from the original recordings; only needed to change them |
| `tests` | Tests of the engine and the window |

A few ideas explain most of the code:

- **A song is a value.** Every edit makes a new version that shares all unchanged parts with the old one. Undo keeps the old versions, and the audio thread can play one while you edit the next.
- **Everything is described once.** Effects are listed in `src/core/effects.cpp`, commands and keys in `MainWindow::defineCommands`. Menus, tooltips, the Helper, the search and the manual are made from these lists, so they cannot disagree.
- **The engine knows nothing about windows.** `Player` turns a song into samples and is used in the same way for listening, exporting and testing.

Run the tests with:

```bash
ctest --test-dir build --output-on-failure
```

They also check the explanations: a control without help text, a manual page that mentions an unknown command, or two commands on the same key make them fail.

GitHub builds and tests every push for Linux and Windows (`.github/workflows/build.yml`). To publish a release, change the version in `CMakeLists.txt` and the text in `packaging/release-notes.md`, then push a tag with the same number, such as `v1.0.0`. The [package repository](https://github.com/dqfc/apt) looks for a new `.deb` file every hour. GitHub also adds it to the repository's old address, for computers that still use that one. The website, with its own downloads, is on the `gh-pages` branch; its README explains how to rebuild it after a release.

## Licence

Lavender Tracker is free software under the [MIT licence](LICENSE), except for the songs in `resources/songs`.

"dragon atlas" by radix is in the public domain. The songs by other musicians belong to their composers, whom the [credits](resources/songs/CREDITS.md) name as far as we know them. We found no licence for these songs, so ask the composer before you use one elsewhere. If you made one of them and do not want it here, tell us and we will take it out.

The recorded sounds in `resources/sounds` were made by other people and are in the public domain (CC0). They come from the [Versilian Community Sample Library](https://github.com/sgossner/VCSL), [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) and [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums). Thank you! The [full list](resources/sounds/CREDITS.md) names every file. All other sounds are computed by the program. You may use any of them in your music, also commercially, without asking or naming anyone.

The downloads also contain Qt (LGPL 3) and SDL (zlib licence). Their terms are in the folder `licenses` of the Windows version, in `usr/share/doc/lavendertracker` inside the AppImage, and [here](packaging/licenses). The `.deb` file uses the Qt of your system instead of bringing its own; its terms are in `/usr/share/doc/lavendertracker/copyright`.
