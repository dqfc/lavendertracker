// The songs by other musicians that are built into the program (resources/songs).
// They belong to their composers; CREDITS.md there names them. The program's own
// demo song is in core/demo_song.h.
#pragma once

#include "../core/song.h"

struct DemoSong {
    const char *id;                            // the name of the file, without .xm
    const char *title, *composer;
    int channels, seconds;                     // for the descriptions; the tests check them
    const char *about;                         // what to look at in it
};

const std::vector<DemoSong> &demoSongs();
Song loadDemoSong(const DemoSong &info);
