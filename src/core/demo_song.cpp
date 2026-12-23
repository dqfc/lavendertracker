#include "demo_song.h"
#include "starter_sounds.h"

namespace {

enum Channel { Kick, Snare, Hats, Bass, Chord1, Chord2, Chord3, Arp, Melody, Echo, kChannels };
enum Sound { sKick = 1, sClap, sHat, sOpenHat, sBass, sPiano, sMusicBox, sLead, sSoft, sPad, sBell, sRiser, sCrash, sSnare };

int n(const char *name) { return noteFromName(QString::fromLatin1(name)); }

struct Writer {
    Pattern &p;
    Cell &note(int row, int ch, int instr, const char *name, int volume = -1)
    {
        Cell &c = p.at(row, ch);
        c.note = uint8_t(n(name));
        c.instr = uint8_t(instr);
        if (volume >= 0) { c.volCmd = VolCmd::Volume; c.vol = uint8_t(volume); }
        return c;
    }
    void fx(int row, int ch, char letter, int param) { p.at(row, ch).setEffect(letter, param); }
    void off(int row, int ch) { p.at(row, ch).note = kNoteOff; }
};

// Four bars: A minor, F, C, G. Three notes each, chosen so that the hands
// barely move from one chord to the next.
const char *const kChords[4][3] = {{"A-4", "C-5", "E-5"}, {"A-4", "C-5", "F-5"}, {"G-4", "C-5", "E-5"}, {"G-4", "B-4", "D-5"}};
const char *const kRoots[4] = {"A-3", "F-3", "C-4", "G-3"};
const char *const kArp[4][4] = {{"A-4", "E-5", "C-6", "E-5"}, {"F-4", "C-5", "A-5", "C-5"},
                                {"G-4", "E-5", "C-6", "E-5"}, {"G-4", "D-5", "B-5", "D-5"}};

void chords(Writer &w, int instr, int volume, bool rhythmic)
{
    for (int bar = 0; bar < 4; ++bar)
        for (int voice = 0; voice < 3; ++voice) {
            w.note(bar * 16, Chord1 + voice, instr, kChords[bar][voice], volume);
            if (rhythmic) {
                w.note(bar * 16 + 6, Chord1 + voice, instr, kChords[bar][voice], volume - 12);
                w.note(bar * 16 + 12, Chord1 + voice, instr, kChords[bar][voice], volume - 6);
            }
        }
}

void arpeggio(Writer &w, int volume)
{
    for (int row = 0; row < 64; row += 2) {
        w.note(row, Arp, sMusicBox, kArp[row / 16][(row / 2) % 4], volume - (row % 4 ? 8 : 0));
        w.fx(row, Arp, 'X', (row / 2) % 2 ? 0xB0 : 0x50);   // left, right, left...
    }
}

void beat(Writer &w, bool full)
{
    for (int row = 0; row < 64; row += 4)
        if (full || row % 8 == 0) w.note(row, Kick, sKick, "C-5");
    if (!full) w.note(26, Kick, sKick, "C-5", 48), w.note(58, Kick, sKick, "C-5", 48);
    for (int row = 4; row < 64; row += 8) w.note(row, Snare, full ? sClap : sSnare, "C-5");
    for (int row = 0; row < 64; row += 2) {
        const bool open = full && row % 4 == 2;
        w.note(row, Hats, open ? sOpenHat : sHat, "C-5", row % 4 ? 38 : 22);
        if (row % 4 == 2 && !open) w.fx(row, Hats, 'S', 0xD1);   // a touch late: swing
    }
}

void bass(Writer &w)
{
    static const int steps[] = {0, 3, 6, 8, 11, 14};
    for (int bar = 0; bar < 4; ++bar)
        for (int s : steps) w.note(bar * 16 + s, Bass, sBass, kRoots[bar], s == 0 ? 64 : 52);
    // Slide into the next chord instead of jumping.
    Cell &c = w.note(62, Bass, sBass, "A-3", 52);
    c.setEffect('G', 0x30);
}

struct Tune { int row; const char *note; int length; };

void melody(Writer &w, int instr, const std::vector<Tune> &tune, int volume)
{
    for (const Tune &t : tune) {
        w.note(t.row, Melody, instr, t.note, volume);
        // Long notes get vibrato, but only after they have settled.
        for (int r = t.row + 3; r < t.row + t.length && t.length >= 6; ++r) w.fx(r, Melody, 'H', r == t.row + 3 ? 0x43 : 0x00);
        if (t.row + t.length < 64) w.off(t.row + t.length, Melody);
        // The echo: the same tune in another channel, later and quieter.
        if (t.row + 3 < 64) w.note(t.row + 3, Echo, instr, t.note, volume / 3);
        if (t.row + 3 + t.length < 64) w.off(t.row + 3 + t.length, Echo);
    }
    w.fx(0, Melody, 'X', 0x70);
    w.fx(3, Echo, 'X', 0xC0);
}

} // namespace

Song makeDemoSong()
{
    Song song = Song::makeEmpty(kChannels, 64);
    song.title = "Lavender Fields";
    song.tempo = 118;
    song.mixVolume = 72;
    song.message =
        "Welcome to the demo song! Things to look at:\n"
        "\n"
        "* Pattern 0, channel 8 (Arpeggio): effect X places each note left or right.\n"
        "* Pattern 1, channel 3 (Hats): different volumes make the rhythm breathe,\n"
        "  and effect SD1 plays some hits slightly late for a bit of swing.\n"
        "* Pattern 1, row 62, channel 4 (Bass): effect G glides into the next chord.\n"
        "* Pattern 2, channels 9 and 10: the echo is just the melody copied three\n"
        "  rows later at a third of the volume.\n"
        "* Pattern 2, row 60, channel 2: effect Q plays a drum roll.\n"
        "* Pattern 3, channel 9: effect H adds vibrato to long notes.\n"
        "* Pattern 5: effect W fades the whole song out.\n"
        "\n"
        "Put the cursor on any of these and read the panel on the right.\n"
        "Change anything you like. You cannot break it, and Ctrl+Z undoes it.";

    const char *const names[kChannels] = {"Kick", "Snare", "Hats", "Bass", "Chord low", "Chord mid", "Chord high", "Arpeggio", "Melody", "Echo"};
    const int volumes[kChannels] = {64, 56, 44, 60, 40, 40, 40, 40, 54, 54};
    for (int i = 0; i < kChannels; ++i) {
        song.channels[size_t(i)].name = names[i];
        song.channels[size_t(i)].volume = volumes[i];
    }
    song.channels[Chord1].panning = 22;
    song.channels[Chord3].panning = 42;

    for (const char *id : {"kick", "clap", "hat", "openhat", "pluckbass", "epiano", "musicbox", "superlead", "softlead", "pad", "bell", "riser", "crash", "snare"})
        song.addInstrument(makeStarterSound(QString::fromLatin1(id)));

    const std::vector<Tune> verse = {{0, "E-5", 6}, {6, "D-5", 2}, {8, "C-5", 4}, {12, "D-5", 4}, {16, "C-5", 8}, {26, "A-4", 6},
                                     {32, "E-5", 6}, {38, "G-5", 2}, {40, "E-5", 8}, {48, "D-5", 8}, {56, "B-4", 4}, {60, "D-5", 4}};
    const std::vector<Tune> chorus = {{0, "A-5", 4}, {4, "G-5", 2}, {6, "E-5", 6}, {12, "G-5", 4}, {16, "A-5", 6}, {22, "C-6", 2}, {24, "A-5", 8},
                                      {32, "G-5", 4}, {36, "E-5", 2}, {38, "C-5", 2}, {40, "D-5", 4}, {44, "E-5", 4}, {48, "D-5", 6},
                                      {54, "E-5", 2}, {56, "G-5", 4}, {60, "B-5", 4}};
    const std::vector<Tune> quiet = {{0, "E-6", 14}, {16, "C-6", 14}, {32, "G-5", 14}, {48, "D-6", 14}};

    for (int i = 1; i < 6; ++i) song.addPattern(64);
    {
        Writer w{song.editPattern(0)};
        w.p.name = "Intro";
        chords(w, sPiano, 48, false);
        arpeggio(w, 44);
        for (int row = 32; row < 64; row += 4) w.note(row, Hats, sHat, "C-5", 20);
    }
    {
        Writer w{song.editPattern(1)};
        w.p.name = "Verse";
        beat(w, false);
        bass(w);
        chords(w, sPiano, 44, true);
        arpeggio(w, 34);
    }
    {
        Writer w{song.editPattern(2)};
        w.p.name = "Verse + tune";
        beat(w, false);
        bass(w);
        chords(w, sPiano, 40, true);
        arpeggio(w, 26);
        melody(w, sSoft, verse, 60);
        w.note(60, Snare, sSnare, "C-5", 30).setEffect('Q', 0x93);
        w.fx(61, Snare, 'Q', 0x00);
        w.fx(62, Snare, 'Q', 0x00);
        w.fx(63, Snare, 'Q', 0x00);
    }
    {
        Writer w{song.editPattern(3)};
        w.p.name = "Chorus";
        beat(w, true);
        bass(w);
        chords(w, sPad, 54, false);
        arpeggio(w, 40);
        melody(w, sLead, chorus, 50);
        w.note(0, Hats, sCrash, "C-5", 40);
        w.p.at(2, Hats) = Cell{};
    }
    {
        Writer w{song.editPattern(4)};
        w.p.name = "Breakdown";
        chords(w, sPad, 60, false);
        melody(w, sBell, quiet, 44);
        for (int bar = 0; bar < 4; ++bar) w.note(bar * 16, Bass, sBass, kRoots[bar], 44);
        w.note(40, Snare, sRiser, "C-5", 40);
        for (int row = 56; row < 64; row += 2) w.note(row, Kick, sKick, "C-5", 30 + (row - 56) * 4);
    }
    {
        Writer w{song.editPattern(5)};
        w.p.name = "Ending";
        for (int v = 0; v < 3; ++v) w.note(0, Chord1 + v, sPad, kChords[0][v], 60);
        w.note(0, Bass, sBass, "A-3", 60);
        w.note(0, Melody, sBell, "A-5", 44);
        w.note(0, Kick, sKick, "C-5");
        w.note(0, Hats, sCrash, "C-5", 40);
        for (int row = 0; row < 32; row += 2) {
            w.note(row, Arp, sMusicBox, kArp[0][(row / 2) % 4], 40 - row);
        }
        for (int row = 16; row < 48; ++row) w.fx(row, Echo, 'W', row == 16 ? 0x01 : 0x00);
        w.fx(47, Kick, 'C', 0x00);
    }
    song.orders = {0, 1, 2, 3, 4, 2, 3, 3, 5};
    return song;
}
