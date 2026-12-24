A music tracker in the style of Impulse Tracker, Schism Tracker and OpenMPT, made for people who have never used one. Everything is explained inside the program: take the guided tour, point at anything, or press F1 for the manual.

## New in 1.1.0

- **File, Export stems** takes a song apart into several sound files, for mixing it in another program: one for each channel, one for each instrument, or one for any group of them, such as all drums. Together they are exactly the whole song.
- This replaces the option "One file for each channel" under **File, Export as a sound file**. In loud songs, its files did not quite add up to the song.
- An export now replaces an existing file only once it has succeeded.

## Download

**Windows 10 (1809 or newer) and Windows 11, 64-bit:** `LavenderTracker-@VERSION@-windows-x64-setup.exe`
Start it and follow the installer. It does not need an administrator. It is not signed, so Windows may warn you first: choose **More info**, then **Run anyway**. To use the program without installing it, take `LavenderTracker-@VERSION@-windows-x64.zip` instead, extract the whole folder and start `lavendertracker.exe` inside it.

**Ubuntu, Debian, Linux Mint and similar, 64-bit:** `lavendertracker_@VERSION@_amd64.deb`
Open a terminal in the folder with the file and run `sudo apt install ./lavendertracker_@VERSION@_amd64.deb`. It then appears in your applications menu. It needs Ubuntu 22.04, Debian 12 or newer. To remove it, run `sudo apt remove lavendertracker`. To get new versions with your system updates, [add the package repository](https://dqfc.github.io/lavendertracker/#download) instead.

**Any other Linux, 64-bit:** `LavenderTracker-@VERSION@-linux-x86_64.AppImage`
Make the file executable (in its properties, or with `chmod +x`) and start it. It needs a system from 2022 or newer, such as Ubuntu 22.04.

`SHA256SUMS.txt` lets you check that a download is complete.

## What it can do

- Pattern editor, song order, sample editor, instrument page and mixer
- 18 demo songs, a guided tour and a manual
- A library of 72 ready-made sounds: drums, basses, chiptune waves, and recordings of a grand piano, strings, wind instruments, a drum kit and more. All are free to use in your music
- Opens .it, .xm, .s3m and .mod. Saves .lavender and .it, and exports WAV files or stems
- Shortcuts that follow a few simple rules, can all be changed, and include a classic tracker set

It does not support plug-ins (VST) or MIDI. To load MP3, FLAC or OGG files as sounds, the free program [ffmpeg](https://ffmpeg.org) must be installed; the `.deb` file brings it along. WAV files always work.

Lavender Tracker is free software under the MIT licence. The recordings are in the public domain; `sounds.md` among the licence files says who made them. The demo songs by other musicians are not covered by the MIT licence: "dragon atlas" is in the public domain, and the others belong to their composers, whom `songs.md` names.
