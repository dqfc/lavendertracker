// The song model: everything that gets saved in a file.
//
//   Song
//    |- orders       the running order ("play pattern 0, then 1, then 1 again...")
//    |- patterns     grids of notes; each has rows (time) and channels (voices)
//    |- instruments  the sounds; each one owns one or more Samples (recordings)
//    '- channels     mixer settings for each column of the pattern
//
// Song is a plain value type. Patterns and instruments are held by shared
// pointers and copied only when they are changed ("copy on write"), so taking a
// snapshot of a whole song is cheap. Undo and the audio thread both rely on
// this: the audio thread always plays an immutable snapshot, and so never sees
// a half-finished edit.
#pragma once

#include <QString>
#include <QStringList>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// ---------------------------------------------------------------- limits ---
constexpr int kMaxChannels = 64;
constexpr int kMaxPatterns = 200;
constexpr int kMaxOrders = 256;
constexpr int kMaxInstruments = 99;
constexpr int kMaxSamplesPerInstrument = 32;
constexpr int kMaxRows = 256;
constexpr int kNumNotes = 120;       // C-0 .. B-9

// ----------------------------------------------------------------- notes ---
// 0 means "empty". 1..120 are C-0..B-9. The rest are special.
constexpr uint8_t kNoteNone = 0;
constexpr uint8_t kNoteMin = 1;
constexpr uint8_t kNoteMax = 120;
constexpr uint8_t kNoteMiddleC = 61; // C-5: a sample plays at its own speed here
constexpr uint8_t kNoteFade = 253;
constexpr uint8_t kNoteCut = 254;
constexpr uint8_t kNoteOff = 255;

inline bool isRealNote(int n) { return n >= kNoteMin && n <= kNoteMax; }
inline bool isSpecialNote(int n) { return n >= kNoteFade; }
QString noteName(int note);                    // "C-5", "F#4", "===", "..."
int noteFromName(const QString &text);         // the reverse; -1 if not a note

// ------------------------------------------------------------------ cell ---
// What the volume column of a cell can do.
enum class VolCmd : uint8_t {
    None, Volume, Panning, FineUp, FineDown, SlideUp, SlideDown,
    PitchDown, PitchUp, TonePorta, Vibrato
};
char volCmdLetter(VolCmd c);                   // 'v', 'p', 'a' ... or 0
VolCmd volCmdFromLetter(char c);
int volCmdMax(VolCmd c);                       // 64 for volume/panning, else 9

// One box of the pattern grid.
struct Cell {
    uint8_t note = kNoteNone;
    uint8_t instr = 0;                         // 0 = none, else 1-based
    VolCmd volCmd = VolCmd::None;
    uint8_t vol = 0;
    uint8_t effect = 0;                        // 0 = none, 1..26 = A..Z
    uint8_t param = 0;

    bool isEmpty() const {
        return !note && !instr && volCmd == VolCmd::None && !effect && !param;
    }
    char effectLetter() const { return effect ? char('A' + effect - 1) : 0; }
    void setEffect(char letter, int p) {
        effect = letter ? uint8_t(letter - 'A' + 1) : 0;
        param = uint8_t(p);
    }
    bool operator==(const Cell &o) const {
        return note == o.note && instr == o.instr && volCmd == o.volCmd &&
               vol == o.vol && effect == o.effect && param == o.param;
    }
    bool operator!=(const Cell &o) const { return !(*this == o); }
};

// --------------------------------------------------------------- pattern ---
class Pattern {
public:
    explicit Pattern(int rows = 64, int channels = 8)
        : m_rows(rows), m_channels(channels), m_cells(size_t(rows) * channels) {}

    QString name;
    int rows() const { return m_rows; }
    int channels() const { return m_channels; }
    void resize(int rows, int channels);

    const Cell &at(int row, int ch) const { return m_cells[size_t(row) * m_channels + ch]; }
    Cell &at(int row, int ch) { return m_cells[size_t(row) * m_channels + ch]; }
    bool contains(int row, int ch) const {
        return row >= 0 && ch >= 0 && row < m_rows && ch < m_channels;
    }
    bool isEmpty() const;

private:
    int m_rows, m_channels;
    std::vector<Cell> m_cells;
};

// ---------------------------------------------------------------- sample ---
// The recorded sound itself. Never changed once made; editing builds a new one.
struct SampleData {
    std::vector<int16_t> pcm;                  // interleaved when stereo
    int channels = 1;
    int frames() const { return channels ? int(pcm.size() / size_t(channels)) : 0; }
};
using SampleDataPtr = std::shared_ptr<const SampleData>;

enum class LoopMode : uint8_t { Off, Forward, PingPong };

struct Loop {
    LoopMode mode = LoopMode::Off;
    int start = 0;
    int end = 0;                               // one past the last frame
    bool active() const { return mode != LoopMode::Off && end > start; }
};

struct Sample {
    QString name;
    SampleDataPtr data;
    int c5speed = 44100;                       // playback rate for C-5, in Hz
    int volume = 64;                           // default note volume, 0..64
    int globalVolume = 64;                     // overall level, 0..64
    int panning = -1;                          // -1 = leave alone, else 0..64
    Loop loop;                                 // repeats for ever
    Loop sustain;                              // repeats until note off
    // Built-in vibrato (a gentle automatic pitch wobble).
    int vibSpeed = 0, vibDepth = 0, vibRate = 0, vibWave = 0;

    int frames() const { return data ? data->frames() : 0; }
    bool isEmpty() const { return frames() == 0; }
    void clampLoops();
};

// ------------------------------------------------------------ instrument ---
struct EnvPoint { int tick; int value; };

// A line graph that shapes a note over time.
struct Envelope {
    bool enabled = false;
    bool loop = false;
    bool sustain = false;
    bool carry = false;                        // keep going across new notes
    int loopStart = 0, loopEnd = 0;            // indexes into points
    int susStart = 0, susEnd = 0;
    std::vector<EnvPoint> points;

    double valueAt(double tick) const;         // straight lines between points
    int length() const { return points.empty() ? 0 : points.back().tick; }
    void sanitize(int minValue, int maxValue);
};
constexpr int kMaxEnvPoints = 25;

enum class NewNoteAction : uint8_t { Cut, Continue, NoteOff, Fade };
enum class DupCheck : uint8_t { Off, Note, Sample, Instrument };
enum class DupAction : uint8_t { Cut, NoteOff, Fade };

struct KeyMapEntry {
    uint8_t note;                              // note to really play, 1..120
    uint8_t sample;                            // index into samples
};

struct Instrument {
    QString name;
    std::vector<Sample> samples;
    std::array<KeyMapEntry, kNumNotes> keymap;

    int globalVolume = 128;                    // 0..128
    int panning = -1;                          // -1 = leave alone, else 0..64
    int fadeOut = 0;                           // 0..256; higher fades faster
    NewNoteAction nna = NewNoteAction::Cut;
    DupCheck dupCheck = DupCheck::Off;
    DupAction dupAction = DupAction::Cut;
    int pitchPanSep = 0;                       // -32..32
    int pitchPanCenter = 60;                   // 0-based note
    int randomVolume = 0;                      // 0..100 percent
    int randomPanning = 0;                     // 0..64
    int cutoff = -1;                           // -1 = filter off, else 0..127
    int resonance = -1;                        // -1 = off, else 0..127
    Envelope volEnv, panEnv, pitchEnv;
    bool pitchEnvIsFilter = false;

    Instrument();
    void resetKeymap();
    bool hasSound() const;
};

// --------------------------------------------------------------- channel ---
struct ChannelInfo {
    QString name;
    int volume = 64;                           // 0..64
    int panning = 32;                          // 0 left .. 32 middle .. 64 right
    bool surround = false;
    bool muted = false;
};

// ------------------------------------------------------------------ song ---
constexpr uint8_t kOrderSkip = 254;            // "+++": a divider, ignored
constexpr uint8_t kOrderEnd = 255;             // "---": the song stops here

struct Song {
    QString title;
    QString message;                           // free text notes
    std::vector<ChannelInfo> channels;
    std::vector<uint8_t> orders;
    std::vector<std::shared_ptr<Pattern>> patterns;
    std::vector<std::shared_ptr<Instrument>> instruments;   // [0] is "01"

    int speed = 6;                             // ticks per row
    int tempo = 125;                           // 32..255
    int globalVolume = 128;                    // 0..128
    int mixVolume = 64;                        // 0..128
    int separation = 128;                      // stereo width, 0..128
    bool linearSlides = true;
    bool oldEffects = false;
    bool compatGxx = false;
    int rowsPerBeat = 4;
    int rowsPerBar = 16;

    static Song makeEmpty(int channels = 8, int rows = 64);

    int numChannels() const { return int(channels.size()); }
    void setNumChannels(int n);

    const Pattern *pattern(int i) const {
        return i >= 0 && i < int(patterns.size()) ? patterns[size_t(i)].get() : nullptr;
    }
    // instrument() uses the 1-based numbers shown on screen.
    const Instrument *instrument(int number) const {
        return number >= 1 && number <= int(instruments.size())
                   ? instruments[size_t(number - 1)].get() : nullptr;
    }
    // These make a private copy first if a snapshot still shares the object.
    Pattern &editPattern(int i);
    Instrument &editInstrument(int number);

    int addPattern(int rows);                  // returns its index, or -1 if full
    int addInstrument(const Instrument &ins);  // returns its number, or -1 if full
    int usesOfPattern(int i) const;            // how often it is in the order
    // Beats per minute as a musician would count them.
    double bpm(int atSpeed, int atTempo) const;
    double bpm() const { return bpm(speed, tempo); }
};
using SongPtr = std::shared_ptr<const Song>;
