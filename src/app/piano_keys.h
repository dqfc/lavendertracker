// The computer keyboard as a piano.
//
//   upper row   Q 2 W 3 E R 5 T 6 Y 7 U  I 9 O 0 P     one octave higher
//   lower row   Z S X D C V G B H N J M  , L . ; /     the current octave
//
// Keys are recognised by their position, so the piano has the same shape on
// QWERTZ, AZERTY and other layouts, whatever is printed on them.
#pragma once

#include <QString>
#include <QStringList>

class QKeyEvent;

namespace PianoKeys {
// Semitones above the C of the current octave, or -1 if not a piano key.
int offsetFor(const QKeyEvent *e);
// The note (1..120) for a key press, or 0.
int noteFor(const QKeyEvent *e, int octave);
// What is printed on the keys that play this offset, e.g. "Q" and ",".
QStringList labels(int offset);
// "QWERTY", "QWERTZ" or "AZERTY": only changes the labels.
QStringList layouts();
QString layout();
void setLayout(const QString &name);
// A stable number for a held key, for note on and note off.
int keyId(const QKeyEvent *e);
}
