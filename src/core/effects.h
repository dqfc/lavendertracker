// The effect catalogue: what each effect is called, what it does and what its
// two hexadecimal digits mean, in plain English.
//
// This one table feeds the effect chooser, the "under the cursor" explanation,
// tooltips and the manual's effect reference, so they always agree. The code
// that actually performs the effects is in engine/player.cpp.
#pragma once

#include "song.h"

#include <functional>

// One adjustable part of an effect's parameter, shown as a slider.
struct EffectField {
    QString label;
    int shift;                                 // position inside the parameter byte
    int min, max, initial;
    QString lowText, highText;                 // what the slider's two ends mean
};

struct EffectInfo {
    QString id;                                // stable name, e.g. "volume-down"
    char letter;
    QString category;
    QString name;                              // "Slide volume down"
    QString summary;                           // one sentence
    QString details;                           // a longer explanation
    QString tip;                               // when to use it, or an example
    int mask, value;                           // applies if (param & mask) == value
    std::vector<EffectField> fields;
    std::function<QString(int param, int speed)> describe;

    bool matches(char l, int param) const { return l == letter && (param & mask) == value; }
    int defaultParam() const;
};

const std::vector<EffectInfo> &effectCatalogue();
// The effects of one category, everyday ones first, for lists people read.
std::vector<const EffectInfo *> effectsIn(const QString &category);
const EffectInfo *findEffect(char letter, int param);
const EffectInfo *findEffectById(const QString &id);
QStringList effectCategories();
QString effectCode(char letter, int param);    // "D04"
// Whether parameter 00 means "same as last time" for this letter.
bool effectRemembers(char letter);

// "Slides the volume down by 4 on every tick, 20 per row."
QString describeEffect(char letter, int param, int speed);
QString describeVolume(VolCmd cmd, int value, int speed);
QString describeNote(int note);
// The volume column commands: letter, name and explanation.
struct VolumeCommandInfo { VolCmd cmd; QString name, summary; };
const std::vector<VolumeCommandInfo> &volumeCommands();
