// Ready-made instruments, so that a newcomer can make music at once without
// hunting for samples. Most are computed from scratch; the ones called "real"
// are recordings in the public domain (see ../io/recorded_sounds.h). All of
// them are free to use in any song.
#pragma once

#include "song.h"

struct StarterSound {
    QString id, name, category, description;
    Instrument (*make)();
    int previewNote = kNoteMiddleC;            // a note that suits it
};

const std::vector<StarterSound> &starterSounds();
Instrument makeStarterSound(const QString &id);
