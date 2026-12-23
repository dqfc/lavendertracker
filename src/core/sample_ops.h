// Things the Sound page can do to a recording. Each takes a sample and returns
// a new one; nothing is changed in place. Ranges are in frames, end exclusive.
#pragma once

#include "song.h"

namespace SampleOps {
SampleDataPtr make(std::vector<int16_t> pcm, int channels);
// From floating point sound in -1..1.
SampleDataPtr fromFloats(const std::vector<double> &mono, double peak = 0);

SampleDataPtr crop(const SampleData &s, int from, int to);
SampleDataPtr remove(const SampleData &s, int from, int to);
SampleDataPtr insert(const SampleData &s, int at, const SampleData &what);
SampleDataPtr silence(const SampleData &s, int from, int to);
SampleDataPtr reverse(const SampleData &s, int from, int to);
// Multiply by a gain that moves in a straight line from g0 to g1.
SampleDataPtr gain(const SampleData &s, int from, int to, double g0, double g1);
SampleDataPtr normalize(const SampleData &s, int from, int to);
SampleDataPtr toMono(const SampleData &s);
SampleDataPtr removeDcOffset(const SampleData &s);
// Blend the sound before the loop start into the loop end, to hide the seam.
SampleDataPtr crossfadeLoop(const SampleData &s, const Loop &loop, int length);

double peak(const SampleData &s, int from, int to);        // 0..1
int nearestZeroCrossing(const SampleData &s, int frame, int reach);
// Best guess at the pitch in Hz when played at `rate`; 0 if there is none.
double detectPitch(const SampleData &s, int rate);
}
