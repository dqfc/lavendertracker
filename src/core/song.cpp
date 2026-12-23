#include "song.h"

#include <algorithm>

static const char *const kNoteNames[12] = {"C-", "C#", "D-", "D#", "E-", "F-",
                                           "F#", "G-", "G#", "A-", "A#", "B-"};

QString noteName(int note)
{
    if (note == kNoteNone) return QStringLiteral("...");
    if (note == kNoteOff) return QStringLiteral("===");
    if (note == kNoteCut) return QStringLiteral("^^^");
    if (note == kNoteFade) return QStringLiteral("~~~");
    if (!isRealNote(note)) return QStringLiteral("???");
    const int n = note - 1;
    return QString::fromLatin1(kNoteNames[n % 12]) + QString::number(n / 12);
}

int noteFromName(const QString &text)
{
    if (text == QLatin1String("...")) return kNoteNone;
    if (text == QLatin1String("===")) return kNoteOff;
    if (text == QLatin1String("^^^")) return kNoteCut;
    if (text == QLatin1String("~~~")) return kNoteFade;
    if (text.size() != 3 || !text[2].isDigit()) return -1;
    const QString head = text.left(2).toUpper();
    for (int i = 0; i < 12; ++i)
        if (head == QLatin1String(kNoteNames[i]))
            return 1 + i + 12 * text[2].digitValue();
    return -1;
}

static const char kVolLetters[] = {0, 'v', 'p', 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};

char volCmdLetter(VolCmd c) { return kVolLetters[int(c)]; }

VolCmd volCmdFromLetter(char c)
{
    for (int i = 1; i < int(sizeof kVolLetters); ++i)
        if (kVolLetters[i] == c) return VolCmd(i);
    return VolCmd::None;
}

int volCmdMax(VolCmd c)
{
    return (c == VolCmd::Volume || c == VolCmd::Panning) ? 64 : 9;
}

// --------------------------------------------------------------- pattern ---
void Pattern::resize(int rows, int channels)
{
    std::vector<Cell> next(size_t(rows) * size_t(channels));
    for (int r = 0; r < std::min(rows, m_rows); ++r)
        for (int c = 0; c < std::min(channels, m_channels); ++c)
            next[size_t(r) * size_t(channels) + size_t(c)] = at(r, c);
    m_cells.swap(next);
    m_rows = rows;
    m_channels = channels;
}

bool Pattern::isEmpty() const
{
    return std::all_of(m_cells.begin(), m_cells.end(),
                       [](const Cell &c) { return c.isEmpty(); });
}

// ---------------------------------------------------------------- sample ---
void Sample::clampLoops()
{
    const int n = frames();
    for (Loop *l : {&loop, &sustain}) {
        l->start = std::clamp(l->start, 0, std::max(0, n - 1));
        l->end = std::clamp(l->end, 0, n);
        if (l->end <= l->start) {
            l->mode = LoopMode::Off;
            l->start = 0;
            l->end = n;
        }
    }
}

// -------------------------------------------------------------- envelope ---
double Envelope::valueAt(double tick) const
{
    if (points.empty()) return 0;
    if (tick <= points.front().tick) return points.front().value;
    for (size_t i = 1; i < points.size(); ++i) {
        if (tick <= points[i].tick) {
            const EnvPoint &a = points[i - 1], &b = points[i];
            if (b.tick == a.tick) return b.value;
            return a.value + (b.value - a.value) * (tick - a.tick) / double(b.tick - a.tick);
        }
    }
    return points.back().value;
}

void Envelope::sanitize(int minValue, int maxValue)
{
    if (points.size() > size_t(kMaxEnvPoints)) points.resize(size_t(kMaxEnvPoints));
    int last = -1;
    for (EnvPoint &p : points) {
        p.value = std::clamp(p.value, minValue, maxValue);
        p.tick = std::clamp(p.tick, last + 1, 9999);
        last = p.tick;
    }
    if (!points.empty()) points.front().tick = 0;
    const int top = std::max(0, int(points.size()) - 1);
    loopStart = std::clamp(loopStart, 0, top);
    loopEnd = std::clamp(loopEnd, loopStart, top);
    susStart = std::clamp(susStart, 0, top);
    susEnd = std::clamp(susEnd, susStart, top);
    if (points.empty()) enabled = false;
}

// ------------------------------------------------------------ instrument ---
Instrument::Instrument() { resetKeymap(); }

void Instrument::resetKeymap()
{
    for (int i = 0; i < kNumNotes; ++i)
        keymap[size_t(i)] = {uint8_t(i + 1), 0};
}

bool Instrument::hasSound() const
{
    return std::any_of(samples.begin(), samples.end(),
                       [](const Sample &s) { return !s.isEmpty(); });
}

// ------------------------------------------------------------------ song ---
Song Song::makeEmpty(int channels, int rows)
{
    Song s;
    s.channels.resize(size_t(channels));
    s.patterns.push_back(std::make_shared<Pattern>(rows, channels));
    s.orders.push_back(0);
    return s;
}

void Song::setNumChannels(int n)
{
    n = std::clamp(n, 1, kMaxChannels);
    channels.resize(size_t(n));
    for (size_t i = 0; i < patterns.size(); ++i)
        if (patterns[i]->channels() != n)
            editPattern(int(i)).resize(patterns[i]->rows(), n);
}

Pattern &Song::editPattern(int i)
{
    auto &p = patterns.at(size_t(i));
    if (p.use_count() > 1) p = std::make_shared<Pattern>(*p);
    return *p;
}

Instrument &Song::editInstrument(int number)
{
    auto &p = instruments.at(size_t(number - 1));
    if (p.use_count() > 1) p = std::make_shared<Instrument>(*p);
    return *p;
}

int Song::addPattern(int rows)
{
    if (int(patterns.size()) >= kMaxPatterns) return -1;
    patterns.push_back(std::make_shared<Pattern>(rows, numChannels()));
    return int(patterns.size()) - 1;
}

int Song::addInstrument(const Instrument &ins)
{
    if (int(instruments.size()) >= kMaxInstruments) return -1;
    instruments.push_back(std::make_shared<Instrument>(ins));
    return int(instruments.size());
}

int Song::usesOfPattern(int i) const
{
    return int(std::count(orders.begin(), orders.end(), uint8_t(i)));
}

double Song::bpm(int atSpeed, int atTempo) const
{
    // One tick lasts 2.5 / tempo seconds; a beat is rowsPerBeat rows long.
    const double secondsPerBeat = 2.5 / atTempo * atSpeed * rowsPerBeat;
    return 60.0 / secondsPerBeat;
}
