// The songs under File > Open demo songs. The first is our own, from
// core/demo_song.h. The others (resources/songs) were made by other musicians
// and belong to them; CREDITS.md there names them.
#pragma once

#include "../core/song.h"

struct DemoSong {
    const char *id;                            // the name of the file, without .xm
    const char *title, *composer;
    int channels, seconds;                     // for the descriptions; the tests check them
    const char *about;                         // what to look at in it
    bool ours = false;
};

const std::vector<DemoSong> &demoSongs();
Song loadDemoSong(const DemoSong &info);
