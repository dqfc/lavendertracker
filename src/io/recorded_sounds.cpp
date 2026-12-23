#include "recorded_sounds.h"

#include "files.h"

#include <QDir>
#include <QFile>
#include <algorithm>
#include <cstdlib>

// The files are built into this library; Qt has to be told so once. This must
// not be inside a namespace.
static void openResources()
{
    Q_INIT_RESOURCE(sounds_keys);
    Q_INIT_RESOURCE(sounds_strings);
    Q_INIT_RESOURCE(sounds_wind);
    Q_INIT_RESOURCE(sounds_percussion);
}

namespace {

QString folderPath(const QString &folder)
{
    static const bool once = (openResources(), true);
    Q_UNUSED(once);
    return ":/sounds/" + folder + "/";
}

Sample read(const QString &path, const QString &name, int volume)
{
    Sample s;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || !Files::readWav(f.readAll(), s).isEmpty())
        qFatal("The built-in sound %s is missing or damaged.", qPrintable(path));
    s.name = name;
    s.volume = volume;
    return s;
}

// "Cs3" is C sharp 3, a semitone above C3. C4 is middle C, which we call C-5.
int noteOfFile(const QString &file)
{
    static const QString steps = "C D EF G A B";
    const int sharp = file[1] == QLatin1Char('s') ? 1 : 0;
    return kNoteMiddleC + steps.indexOf(file[0]) + sharp + 12 * (file[1 + sharp].digitValue() - 4);
}

} // namespace

Instrument Recorded::instrument(const QString &name, const QString &folder, int volume, int fadeOut)
{
    Instrument ins;
    ins.name = name;
    ins.fadeOut = fadeOut;
    std::vector<int> notes;
    for (const QString &file : QDir(folderPath(folder)).entryList({"*.wav"}, QDir::Files)) {
        const int note = noteOfFile(file);
        const auto at = std::lower_bound(notes.begin(), notes.end(), note) - notes.begin();
        notes.insert(notes.begin() + at, note);
        ins.samples.insert(ins.samples.begin() + at, read(folderPath(folder) + file, name + " " + noteName(uint8_t(note)), volume));
    }
    for (int i = 0; i < kNumNotes; ++i) {
        size_t best = 0;
        for (size_t k = 1; k < notes.size(); ++k)
            if (std::abs(notes[k] - (i + 1)) < std::abs(notes[best] - (i + 1))) best = k;
        ins.keymap[size_t(i)].sample = uint8_t(best);
    }
    return ins;
}

Instrument Recorded::drum(const QString &name, const QString &file, int volume)
{
    Instrument ins;
    ins.name = name;
    ins.samples.push_back(read(folderPath("percussion") + file + ".wav", name, volume));
    return ins;
}

Instrument Recorded::kit(const QString &name, const std::vector<Part> &parts)
{
    Instrument ins;
    ins.name = name;
    ins.nna = NewNoteAction::Continue;         // let the cymbals ring
    ins.dupCheck = DupCheck::Sample;
    for (const Part &p : parts) ins.samples.push_back(read(folderPath("percussion") + p.file + ".wav", p.name, p.volume));
    for (int i = 0; i < kNumNotes; ++i) {
        size_t best = 0;
        for (size_t k = 0; k < parts.size(); ++k)
            if (parts[k].key <= i % 12) best = k;
        ins.keymap[size_t(i)] = {kNoteMiddleC, uint8_t(best)};
    }
    return ins;
}
