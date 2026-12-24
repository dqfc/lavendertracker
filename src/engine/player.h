// The player turns a Song into sound.
//
// How a tracker plays, in short:
//   * A song is a list of rows. Each row lasts `speed` ticks.
//   * A tick lasts 2.5 / tempo seconds (20 ms at the usual tempo of 125).
//   * On the first tick of a row, new notes start.
//   * On every tick, effects (slides, vibrato...) and envelopes move a step.
//   * Between ticks, all sounding voices are mixed together.
//
// The rules follow Impulse Tracker, which is also what Schism Tracker and
// OpenMPT's IT mode follow, so songs exchanged with them sound alike.
//
// Player has no locks and no Qt objects. AudioEngine wraps it for live use and
// the exporter runs its own private copy.
#pragma once

#include "../core/song.h"

#include <array>
#include <functional>
#include <random>
#include <vector>

enum class PlayMode { Stopped, Song, Pattern, Row };
enum class Interpolation { None, Linear, Smooth };

struct PlayPosition {
    PlayMode mode = PlayMode::Stopped;
    int order = 0, pattern = 0, row = 0;
    int speed = 6, tempo = 125;
};

class Player {
public:
    static constexpr int kPreviewChannels = 16;
    static constexpr int kTotalChannels = kMaxChannels + kPreviewChannels;
    static constexpr int kMaxVoices = 192;

    explicit Player(int sampleRate = 48000);

    void setSampleRate(int rate) { m_rate = rate; }
    int sampleRate() const { return m_rate; }
    void setInterpolation(Interpolation i) { m_interp = i; }

    // Swap in a new snapshot. Safe while playing; mixer moves are picked up.
    void setSong(SongPtr song);
    const SongPtr &song() const { return m_song; }

    // --- transport ---
    // Playing from the middle first "chases" from the start of the song, so
    // tempo and volume changes made earlier are in force.
    void playSong(int order = 0, int row = 0);
    void playPattern(int pattern, int row, int orderHint, bool loop = true);
    void playRow(int pattern, int row, int orderHint);
    void stop();                               // stop and silence everything
    void silence();                            // silence, keep playing
    void releaseAll();                         // note off for everything
    void setRepeatSong(bool on) { m_repeat = on; }
    void setStopWhenLooping(bool on) { m_stopOnVisited = on; }
    PlayPosition position() const { return m_pos; }
    bool isPlaying() const { return m_mode != PlayMode::Stopped; }
    bool hasActiveVoices() const;
    int activeVoiceCount() const;

    // --- trying out sounds from the keyboard ---
    // key identifies the held key so that it can be released later. A volume of
    // -1 uses the sample's own; a sample of -1 uses the instrument's key map.
    void previewOn(int key, int instr, int note, int volume = -1, int sample = -1);
    void previewOff(int key);
    // An instrument that is not part of the song, for browsing sounds. Play it
    // with previewOn(key, kAudition, note).
    static constexpr int kAudition = 1000;
    void setAudition(std::shared_ptr<const Instrument> ins) { m_audition = std::move(ins); }
    void previewAllOff();
    // Playback position (frame) of a previewed or playing sample; -1 if none.
    double samplePosition(int instr, int sample) const;
    // Envelope position in ticks of the newest voice of this instrument; -1 if
    // none. which: 0 volume, 1 panning, 2 pitch/filter.
    int envelopePosition(int instr, int which) const;

    // Fills `out` with interleaved stereo.
    void render(float *out, int frames);
    // The same, taken apart: partOf(channel, instrument) says into which of the
    // buffers a sound goes. Loud peaks are left alone here, so that the buffers
    // add up to exactly the whole.
    using PartOf = std::function<int(int channel, int instr)>;
    void renderParts(const std::vector<float *> &parts, int frames, const PartOf &partOf);

    // Peak level since the last call, per pattern channel (0..1 or more).
    float takePeak(int channel);

    // Work out the song's length by running it silently.
    struct Length { double seconds = 0; bool loops = false; };
    static Length measure(const SongPtr &song);

    static double noteFrequency(int note, int c5speed);

private:
    struct EnvState { int tick = 0; bool ended = false; };

    struct Voice {
        bool active = false, background = false, dying = false;
        int owner = -1;
        int instr = 0, sample = 0, key = 0;
        double pos = 0;
        int dir = 1;
        double freq = 0;
        bool keyOff = false, fading = false;
        double fade = 1.0, quickRelease = 0;
        EnvState volEnv, panEnv, pitchEnv;
        bool volEnvOn = true, panEnvOn = true, pitchEnvOn = true;
        double volume = 1, pan = 32;
        bool surround = false, tremorMute = false;
        double randVol = 1, randPan = 0;
        double vibPos = 0, vibDepth = 0;
        int cutoff = 127, resonance = 0;
        bool filterOn = false;
        float fa = 1, fb0 = 0, fb1 = 0;
        float y1[2] = {0, 0}, y2[2] = {0, 0};
        float gainL = 0, gainR = 0, targetL = 0, targetR = 0;
        bool fresh = true;
        unsigned age = 0;
    };

    struct Chan {
        Cell cell;
        int instr = 0, note = 0;
        int volume = 64, chanVol = 64;
        double pan = 32;
        bool surround = false;
        double freq = 0, portaTarget = 0;
        int voice = -1;
        int previewKey = -1;

        // Effects given parameter 00 repeat their last value; kept here.
        uint8_t memSlide = 0, memPitch = 0, memPorta = 0, memChanSlide = 0;
        uint8_t memPanSlide = 0, memGlobalSlide = 0, memTremor = 0, memArp = 0;
        uint8_t memOffset = 0, memRetrig = 0, memS = 0, memTempo = 0, memVolCol = 0;
        int offsetHigh = 0;
        int vibSpeed = 0, vibDepth = 0, vibPos = 0, vibWave = 0;
        bool vibFine = false;
        int tremSpeed = 0, tremDepth = 0, tremPos = 0, tremWave = 0;
        int panbSpeed = 0, panbDepth = 0, panbPos = 0, panbWave = 0;
        bool glissando = false;
        int retrigCount = 0, tremorCount = 0;
        bool tremorOff = true;                  // so that it begins with "on"
        int delay = 0, cutTick = -1;
        int loopRow = 0, loopCount = 0;
        int nnaOverride = -1;
    };

    // What the effects of one tick add on top of a channel's lasting state.
    struct TickMod {
        double semitones = 0, pitchUnits = 0;
        double volume = 0, pan = 0;
        bool mute = false;
    };

    void resetPlayback();
    bool chase(int order, int row);
    void processTick();
    bool startRow();
    void prepareRowEffects();
    void advanceRow();
    void runChannel(int index);
    void runVolumeColumn(Chan &c, int tick, TickMod &mod);
    void runEffect(int index, Chan &c, int tick, TickMod &mod);
    void runSpecial(int index, Chan &c, int tick);
    void triggerCell(int index, Chan &c);
    void startVoice(int index, Chan &c, int instr, int sample, int note, double freq);
    void retireVoice(int index, const Chan &c, int instr, int sample, int note);
    void applyVoiceState(const Chan &c, const TickMod &mod);
    void updateVoice(Voice &v);
    void kill(Voice &v);
    int allocVoice();
    Voice *voiceOf(const Chan &c);
    template <class Target> void mixVoices(int frames, Target target);
    void mixVoice(Voice &v, float *out, int frames);
    void updateFilter(Voice &v, double envFactor);

    double slideFreq(double freq, double units) const;
    static int slideAmount(int param, bool first);
    double wave(int type, int pos);
    double random01() { return std::uniform_real_distribution<double>(0, 1)(m_rng); }

    const Instrument *instrument(int number) const {
        return number == kAudition ? m_audition.get() : m_song->instrument(number);
    }

    SongPtr m_song;
    std::shared_ptr<const Instrument> m_audition;
    int m_rate;
    Interpolation m_interp = Interpolation::Smooth;
    bool m_repeat = false, m_stopOnVisited = false, m_dry = false;

    PlayMode m_mode = PlayMode::Stopped;
    PlayPosition m_pos;
    bool m_patternLoop = true;
    int m_nextOrder = 0, m_nextRow = 0;
    bool m_needRow = true;
    int m_tick = 0, m_segment = 6, m_rowTicks = 6;
    int m_speed = 6, m_tempo = 125, m_globalVol = 128;
    int m_jumpOrder = -1, m_breakRow = -1, m_loopToRow = -1;
    bool m_looped = false;
    double m_tickRemain = 0;
    unsigned m_age = 0;

    std::array<Chan, kTotalChannels> m_chans;
    std::array<Voice, kMaxVoices> m_voices;
    std::array<float, kTotalChannels> m_peaks{};
    std::vector<std::vector<bool>> m_visited;
    std::minstd_rand m_rng{20240501};
};
