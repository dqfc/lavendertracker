// The songs under File > Open demo songs. The first is our own, from
// core/demo_song.h. The others (resources/songs) were made by other musicians;
// CREDITS.md there names them and says what you may do with each song.
#pragma once

#include "../core/song.h"

struct DemoSong {
    enum Rights { Composers, NobodyKnows, PublicDomain, Ours };
    const char *file;
    const char *title, *composer;
    int channels, seconds;                     // for the descriptions; the tests check them
    const char *about;                         // what to look at in it
    Rights rights = Composers;                 // who it belongs to
    // "Title" by composer, for use in a sentence.
    QString credit() const;
    // What people may do with it, in a sentence or two. Empty for our own.
    QString terms() const;
};

const std::vector<DemoSong> &demoSongs();
Song loadDemoSong(const DemoSong &info);
