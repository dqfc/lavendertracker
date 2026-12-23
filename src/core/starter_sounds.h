// Ready-made instruments, so that a newcomer can make music at once without
// hunting for samples. Every one is computed from scratch, which also means
// they are free to use in any song.
#pragma once

#include "song.h"

struct StarterSound {
    QString id, name, category, description;
    Instrument (*make)();
};

const std::vector<StarterSound> &starterSounds();
Instrument makeStarterSound(const QString &id);
