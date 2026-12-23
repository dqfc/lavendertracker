// The recordings that are built into the program (resources/sounds). They were
// made by other people and are in the public domain; CREDITS.md there names
// them. tools/prepare_sounds.py shows how they were made ready.
#pragma once

#include "../core/song.h"

namespace Recorded {
// An instrument recorded at several pitches, C4.wav being middle C. Each key
// uses the recording nearest to it, so that none is stretched far.
Instrument instrument(const QString &name, const QString &folder, int volume, int fadeOut);

// One drum, from the folder "percussion".
Instrument drum(const QString &name, const QString &file, int volume);

// Several drums in one instrument. "key" counts from C; the layout repeats in
// every octave, and keys without a drum borrow the one below.
struct Part { const char *name, *file; int key, volume; };
Instrument kit(const QString &name, const std::vector<Part> &parts);
}
