#include "player.h"

#include <algorithm>
#include <cmath>
#include <cstring>

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kPeriodBase = 14317056.0;   // for the old "Amiga" slides

Player::Player(int sampleRate) : m_rate(sampleRate)
{
    m_song = std::make_shared<Song>(Song::makeEmpty());
    resetPlayback();
}

double Player::noteFrequency(int note, int c5speed)
{
    return c5speed * std::pow(2.0, (note - kNoteMiddleC) / 12.0);
}

void Player::setSong(SongPtr song)
{
    const SongPtr old = m_song;
    m_song = std::move(song);
    if (!old) return;
    // Moving a mixer slider should be heard straight away, but must not undo
    // what the song's own effects have done since. So only copy what changed.
    if (old->globalVolume != m_song->globalVolume) m_globalVol = m_song->globalVolume;
    if (old->speed != m_song->speed) m_speed = m_song->speed;
    if (old->tempo != m_song->tempo) m_tempo = m_song->tempo;
    const int shared = std::min(old->numChannels(), m_song->numChannels());
    for (int i = 0; i < m_song->numChannels(); ++i) {
        const ChannelInfo &now = m_song->channels[size_t(i)];
        const bool fresh = i >= shared;
        if (fresh || old->channels[size_t(i)].volume != now.volume)
            m_chans[size_t(i)].chanVol = now.volume;
        if (fresh || old->channels[size_t(i)].panning != now.panning ||
            old->channels[size_t(i)].surround != now.surround) {
            m_chans[size_t(i)].pan = now.panning;
            m_chans[size_t(i)].surround = now.surround;
        }
    }
}

// ============================================================ transport ===

void Player::resetPlayback()
{
    m_speed = m_song->speed;
    m_tempo = m_song->tempo;
    m_globalVol = m_song->globalVolume;
    for (int i = 0; i < kMaxChannels; ++i) {
        Chan c;
        if (i < m_song->numChannels()) {
            c.chanVol = m_song->channels[size_t(i)].volume;
            c.pan = m_song->channels[size_t(i)].panning;
            c.surround = m_song->channels[size_t(i)].surround;
        }
        m_chans[size_t(i)] = c;
    }
    for (Voice &v : m_voices)
        if (v.active && v.owner < kMaxChannels) {
            if (m_dry) v.active = false;
            else kill(v);
        }
    m_visited.clear();
    m_jumpOrder = m_breakRow = m_loopToRow = -1;
    m_nextOrder = m_nextRow = 0;
    m_needRow = true;
    m_tick = 0;
    m_looped = false;
}

bool Player::chase(int order, int row)
{
    m_dry = true;
    resetPlayback();
    m_mode = PlayMode::Song;
    const bool stopSetting = m_stopOnVisited, repeatSetting = m_repeat;
    m_stopOnVisited = true;
    m_repeat = false;
    bool found = false;
    while (m_mode == PlayMode::Song) {
        if (m_needRow && m_nextOrder == order && m_nextRow == row) {
            found = true;
            break;
        }
        if (m_needRow && !startRow()) break;
        for (int i = 0; i < m_song->numChannels(); ++i) runChannel(i);
        if (++m_tick >= m_rowTicks) advanceRow();
    }
    for (Voice &v : m_voices)
        if (v.owner < kMaxChannels) v.active = false;
    for (int i = 0; i < kMaxChannels; ++i) m_chans[size_t(i)].voice = -1;
    if (!found) resetPlayback();
    m_stopOnVisited = stopSetting;
    m_repeat = repeatSetting;
    m_visited.clear();
    m_looped = false;
    m_dry = false;
    return found;
}

void Player::playSong(int order, int row)
{
    for (Voice &v : m_voices)
        if (v.active && v.owner < kMaxChannels) kill(v);
    // Dying voices must survive the chase so that they fade without a click.
    const auto fading = m_voices;
    if (order > 0 || row > 0) chase(order, row);
    else resetPlayback();
    m_voices = fading;
    for (int i = 0; i < kMaxChannels; ++i) m_chans[size_t(i)].voice = -1;
    m_nextOrder = order;
    m_nextRow = row;
    m_needRow = true;
    m_mode = PlayMode::Song;
    m_pos.mode = m_mode;
}

void Player::playPattern(int pattern, int row, int orderHint, bool loop)
{
    playSong(std::max(0, orderHint), 0);
    m_mode = PlayMode::Pattern;
    m_patternLoop = loop;
    m_pos.mode = m_mode;
    m_pos.pattern = pattern;
    m_pos.order = std::max(0, orderHint);
    m_nextRow = row;
}

void Player::playRow(int pattern, int row, int orderHint)
{
    playPattern(pattern, row, orderHint, false);
    m_mode = PlayMode::Row;
    m_pos.mode = m_mode;
}

void Player::stop()
{
    m_mode = PlayMode::Stopped;
    m_pos.mode = m_mode;
    silence();
    // Leave slides and the like behind, but keep the mixer as the song has it.
    resetPlayback();
}

void Player::silence()
{
    for (Voice &v : m_voices)
        if (v.active) kill(v);
    for (Chan &c : m_chans) {
        c.voice = -1;
        c.previewKey = -1;
    }
}

void Player::releaseAll()
{
    for (Voice &v : m_voices) v.keyOff = true;
}

bool Player::hasActiveVoices() const { return activeVoiceCount() > 0; }

int Player::activeVoiceCount() const
{
    return int(std::count_if(m_voices.begin(), m_voices.end(),
                             [](const Voice &v) { return v.active && !v.dying; }));
}

float Player::takePeak(int channel)
{
    return std::exchange(m_peaks[size_t(channel)], 0.0f);
}

// ============================================================== preview ===

void Player::previewOn(int key, int instr, int note, int volume, int sample)
{
    const Instrument *ins = instrument(instr);
    if (!ins || !isRealNote(note)) return;
    previewOff(key);
    // Take a free preview channel, or the one that has rung the longest.
    int best = kMaxChannels;
    unsigned oldest = ~0u;
    for (int i = kMaxChannels; i < kTotalChannels; ++i) {
        const Voice *v = voiceOf(m_chans[size_t(i)]);
        if (!v) { best = i; break; }
        if (v->age < oldest) { oldest = v->age; best = i; }
    }
    Chan &c = m_chans[size_t(best)];
    if (Voice *v = voiceOf(c)) kill(*v);
    c = Chan{};
    int playNote = note, index = sample;
    if (sample < 0) {
        const KeyMapEntry &map = ins->keymap[size_t(note - 1)];
        playNote = map.note;
        index = map.sample;
    }
    if (index >= int(ins->samples.size()) || ins->samples[size_t(index)].isEmpty()) return;
    const Sample &smp = ins->samples[size_t(index)];
    c.instr = instr;
    c.note = note;
    c.volume = volume >= 0 ? volume : smp.volume;
    c.previewKey = key;
    if (ins->panning >= 0) c.pan = ins->panning;
    if (smp.panning >= 0) c.pan = smp.panning;
    startVoice(best, c, instr, index, note, noteFrequency(playNote, smp.c5speed));
    applyVoiceState(c, TickMod{});
}

void Player::previewOff(int key)
{
    for (int i = kMaxChannels; i < kTotalChannels; ++i) {
        Chan &c = m_chans[size_t(i)];
        if (c.previewKey != key) continue;
        c.previewKey = -1;
        Voice *v = voiceOf(c);
        if (!v) continue;
        v->keyOff = true;
        // Some instruments would ring for ever after note off. In a song that
        // can be on purpose; when trying out sounds it is only annoying.
        const Instrument *ins = instrument(v->instr);
        if (ins && ins->fadeOut == 0 && v->sample < int(ins->samples.size()) &&
            ins->samples[size_t(v->sample)].loop.active())
            v->quickRelease = 0.08;
    }
}

void Player::previewAllOff()
{
    for (int i = kMaxChannels; i < kTotalChannels; ++i)
        if (m_chans[size_t(i)].previewKey >= 0) previewOff(m_chans[size_t(i)].previewKey);
}

double Player::samplePosition(int instr, int sample) const
{
    const Voice *best = nullptr;
    for (const Voice &v : m_voices)
        if (v.active && !v.dying && v.instr == instr && v.sample == sample &&
            (!best || v.age > best->age))
            best = &v;
    return best ? best->pos : -1;
}

int Player::envelopePosition(int instr, int which) const
{
    const Voice *best = nullptr;
    for (const Voice &v : m_voices)
        if (v.active && !v.dying && v.instr == instr && (!best || v.age > best->age))
            best = &v;
    if (!best) return -1;
    return which == 0 ? best->volEnv.tick : which == 1 ? best->panEnv.tick : best->pitchEnv.tick;
}

// ================================================================= rows ===

bool Player::startRow()
{
    const Song &song = *m_song;
    if (m_mode == PlayMode::Song) {
        // Walk past "+++" markers and missing patterns; wrap or stop at the end.
        int guard = 0;
        for (;;) {
            const int count = int(song.orders.size());
            const bool atEnd = m_nextOrder >= count || song.orders[size_t(m_nextOrder)] == kOrderEnd;
            if (atEnd) {
                m_looped = true;
                if (!m_repeat || m_stopOnVisited || ++guard > 1) {
                    m_mode = PlayMode::Stopped;
                    m_pos.mode = m_mode;
                    return false;
                }
                m_nextOrder = 0;
                m_nextRow = 0;
                m_visited.clear();
                continue;
            }
            if (!song.pattern(song.orders[size_t(m_nextOrder)])) {
                ++m_nextOrder;
                m_nextRow = 0;
                continue;
            }
            break;
        }
        m_pos.order = m_nextOrder;
        m_pos.pattern = song.orders[size_t(m_nextOrder)];
    }
    const Pattern *pat = song.pattern(m_pos.pattern);
    if (!pat) {
        m_mode = PlayMode::Stopped;
        m_pos.mode = m_mode;
        return false;
    }
    if (m_nextRow >= pat->rows()) m_nextRow = 0;
    m_pos.row = m_nextRow;

    if (m_mode == PlayMode::Song && m_stopOnVisited) {
        if (m_visited.size() != song.orders.size()) m_visited.assign(song.orders.size(), {});
        auto &seen = m_visited[size_t(m_pos.order)];
        if (seen.empty()) seen.assign(size_t(kMaxRows), false);
        if (seen[size_t(m_pos.row)]) {
            m_looped = true;
            m_mode = PlayMode::Stopped;
            m_pos.mode = m_mode;
            return false;
        }
        seen[size_t(m_pos.row)] = true;
    }

    const int channels = std::min(song.numChannels(), pat->channels());
    for (int i = 0; i < kMaxChannels; ++i)
        m_chans[size_t(i)].cell = i < channels ? pat->at(m_pos.row, i) : Cell{};
    m_tick = 0;
    m_needRow = false;
    m_jumpOrder = m_breakRow = m_loopToRow = -1;
    prepareRowEffects();
    return true;
}

// Effects that shape the row itself must be known before its first tick.
void Player::prepareRowEffects()
{
    int extraTicks = 0, repeats = 0;
    for (int i = 0; i < m_song->numChannels(); ++i) {
        Chan &c = m_chans[size_t(i)];
        c.delay = 0;
        c.cutTick = -1;
        const char fx = c.cell.effectLetter();
        int p = c.cell.param;
        if (fx == 'A' && p > 0) m_speed = p;
        if (fx == 'T') {
            if (p) c.memTempo = uint8_t(p); else p = c.memTempo;
            if (p >= 0x20) m_tempo = p;
        }
        if (fx != 'S') continue;
        if (p) c.memS = uint8_t(p); else p = c.memS;
        const int x = p & 15;
        switch (p >> 4) {
        case 0x6: extraTicks += x; break;
        case 0xC: c.cutTick = std::max(1, x); break;
        case 0xD: c.delay = std::max(1, x); break;
        case 0xE: if (!repeats) repeats = x; break;
        default: break;
        }
    }
    m_segment = m_speed + extraTicks;
    m_rowTicks = m_segment * (1 + repeats);
    m_pos.speed = m_speed;
    m_pos.tempo = m_tempo;
}

void Player::advanceRow()
{
    m_needRow = true;
    m_tick = 0;
    if (m_mode == PlayMode::Row) {
        m_mode = PlayMode::Stopped;            // the notes ring on
        m_pos.mode = m_mode;
        return;
    }
    if (m_loopToRow >= 0) {
        // Rows inside a pattern loop are meant to repeat: forget them.
        if (m_mode == PlayMode::Song && size_t(m_pos.order) < m_visited.size())
            for (int r = m_loopToRow; r <= m_pos.row && r < int(m_visited[size_t(m_pos.order)].size()); ++r)
                m_visited[size_t(m_pos.order)][size_t(r)] = false;
        m_nextRow = m_loopToRow;
        return;
    }
    const Pattern *pat = m_song->pattern(m_pos.pattern);
    const bool leaves = m_jumpOrder >= 0 || m_breakRow >= 0 || !pat || m_pos.row + 1 >= pat->rows();
    if (!leaves) {
        m_nextRow = m_pos.row + 1;
        return;
    }
    for (Chan &c : m_chans) { c.loopRow = 0; c.loopCount = 0; }
    if (m_mode == PlayMode::Pattern) {
        m_nextRow = std::max(0, m_breakRow);
        if (!m_patternLoop) {
            m_mode = PlayMode::Stopped;
            m_pos.mode = m_mode;
        }
        return;
    }
    m_nextOrder = m_jumpOrder >= 0 ? m_jumpOrder : m_pos.order + 1;
    m_nextRow = std::max(0, m_breakRow);
}

void Player::processTick()
{
    if (m_mode != PlayMode::Stopped && m_needRow) startRow();
    if (m_mode != PlayMode::Stopped) {
        for (int i = 0; i < m_song->numChannels(); ++i) runChannel(i);
        m_pos.tempo = m_tempo;
        if (++m_tick >= m_rowTicks) advanceRow();
    }
    for (int i = kMaxChannels; i < kTotalChannels; ++i)
        if (m_chans[size_t(i)].voice >= 0) applyVoiceState(m_chans[size_t(i)], TickMod{});
    for (Voice &v : m_voices)
        if (v.active && !v.dying) updateVoice(v);
}

// ============================================================= channels ===

Player::Voice *Player::voiceOf(const Chan &c)
{
    if (c.voice < 0) return nullptr;
    Voice &v = m_voices[size_t(c.voice)];
    if (!v.active || v.dying || v.background || &m_chans[size_t(v.owner)] != &c) return nullptr;
    return &v;
}

void Player::runChannel(int index)
{
    Chan &c = m_chans[size_t(index)];
    const int tick = m_tick % m_segment;
    TickMod mod;
    if (m_tick < m_segment && tick == c.delay) triggerCell(index, c);
    if (c.cell.volCmd != VolCmd::None && tick >= c.delay) runVolumeColumn(c, tick, mod);
    if (c.cell.effect) runEffect(index, c, tick, mod);
    if (c.cutTick >= 0 && tick == c.cutTick) {
        if (Voice *v = voiceOf(c)) kill(*v);
        c.voice = -1;
    }
    applyVoiceState(c, mod);
}

void Player::triggerCell(int index, Chan &c)
{
    const Cell &cell = c.cell;
    const char fx = cell.effectLetter();
    const bool glide = fx == 'G' || fx == 'L' || cell.volCmd == VolCmd::TonePorta;
    const bool changed = cell.instr && cell.instr != c.instr;
    if (cell.instr) c.instr = cell.instr;

    const Instrument *ins = instrument(c.instr);
    // An instrument number on its own restarts the last note if it is a
    // different instrument, and otherwise just puts the volume back.
    const int note = isRealNote(cell.note) ? cell.note
                     : (cell.note == kNoteNone && changed) ? c.note : 0;
    const Sample *smp = nullptr;
    int sampleIndex = 0, playNote = note;
    if (ins) {
        const int lookup = note ? note : c.note;
        if (isRealNote(lookup)) {
            const KeyMapEntry &map = ins->keymap[size_t(lookup - 1)];
            sampleIndex = map.sample;
            playNote = map.note;
            if (sampleIndex < int(ins->samples.size()) && !ins->samples[size_t(sampleIndex)].isEmpty())
                smp = &ins->samples[size_t(sampleIndex)];
        }
    }

    if (note) {
        Voice *v = voiceOf(c);
        if (!smp) {
            if (v) kill(*v);
            c.voice = -1;
            c.note = note;
        } else {
            const double freq = noteFrequency(playNote, smp->c5speed);
            if (glide && v) {
                c.portaTarget = freq;
                if (cell.instr && m_song->compatGxx) {
                    v->volEnv = v->panEnv = v->pitchEnv = EnvState{};
                    v->keyOff = v->fading = false;
                    v->fade = 1;
                }
            } else {
                c.freq = freq;
                c.portaTarget = 0;
                c.vibPos = c.vibWave < 4 ? 0 : c.vibPos;
                c.tremPos = c.tremWave < 4 ? 0 : c.tremPos;
                c.retrigCount = 0;
                c.nnaOverride = -1;
                if (cell.instr) {
                    if (ins->panning >= 0) { c.pan = ins->panning; c.surround = false; }
                    if (smp->panning >= 0) { c.pan = smp->panning; c.surround = false; }
                }
                if (cell.instr) c.volume = smp->volume;
                startVoice(index, c, c.instr, sampleIndex, note, freq);
                if (fx == 'O') {
                    const int amount = cell.param ? cell.param : c.memOffset;
                    const int offset = c.offsetHigh * 65536 + amount * 256;
                    if (Voice *nv = voiceOf(c)) {
                        if (offset < smp->frames()) nv->pos = offset;
                        else if (m_song->oldEffects) nv->pos = smp->frames() - 1;
                    }
                }
            }
            c.note = note;
        }
    } else if (cell.note == kNoteOff) {
        if (Voice *v = voiceOf(c)) v->keyOff = true;
    } else if (cell.note == kNoteCut) {
        if (Voice *v = voiceOf(c)) kill(*v);
        c.voice = -1;
    } else if (cell.note == kNoteFade) {
        if (Voice *v = voiceOf(c)) v->fading = true;
    }
    if (cell.instr && smp) c.volume = smp->volume;

    if (cell.volCmd == VolCmd::Volume) c.volume = std::min<int>(cell.vol, 64);
    if (cell.volCmd == VolCmd::Panning) { c.pan = std::min<int>(cell.vol, 64); c.surround = false; }
}

// Returns how far a volume-style slide moves on this tick. The two hex digits
// xy mean: x0 up, 0y down, xF a single small step up, Fy a single step down.
int Player::slideAmount(int param, bool first)
{
    const int x = param >> 4, y = param & 15;
    if (y == 0) return (!first || x == 15) ? x : 0;
    if (x == 0) return (!first || y == 15) ? -y : 0;
    if (y == 15) return first ? x : 0;
    if (x == 15) return first ? -y : 0;
    return first ? 0 : -y;
}

double Player::slideFreq(double freq, double units) const
{
    if (freq <= 0) return freq;
    if (m_song->linearSlides) return std::min(freq * std::pow(2.0, units / 768.0), 1.0e7);
    const double period = std::max(1.0, kPeriodBase / freq - units);
    return kPeriodBase / period;
}

double Player::wave(int type, int pos)
{
    pos &= 255;
    switch (type & 3) {
    case 0: return std::sin(pos * 2 * kPi / 256);
    case 1: return (128 - pos) / 128.0;
    case 2: return pos < 128 ? 1.0 : 0.0;
    default: return random01() * 2 - 1;
    }
}

static double glideToward(double freq, double target, double moved)
{
    if (freq < target) return std::min(std::max(moved, freq), target);
    return std::max(std::min(moved, freq), target);
}

void Player::runVolumeColumn(Chan &c, int tick, TickMod &mod)
{
    const bool first = tick == c.delay;
    int v = c.cell.vol;
    const auto remember = [&] {
        if (v) c.memVolCol = uint8_t(v); else v = c.memVolCol;
    };
    switch (c.cell.volCmd) {
    case VolCmd::FineUp:    remember(); if (first) c.volume += v; break;
    case VolCmd::FineDown:  remember(); if (first) c.volume -= v; break;
    case VolCmd::SlideUp:   remember(); if (!first) c.volume += v; break;
    case VolCmd::SlideDown: remember(); if (!first) c.volume -= v; break;
    case VolCmd::PitchDown:
    case VolCmd::PitchUp:
        if (v) c.memPitch = uint8_t(v * 4);
        if (!first) c.freq = slideFreq(c.freq, (c.cell.volCmd == VolCmd::PitchUp ? 4 : -4) * c.memPitch);
        break;
    case VolCmd::TonePorta: {
        static const int kSpeeds[10] = {0, 1, 4, 8, 16, 32, 64, 96, 128, 255};
        // Unless told otherwise, IT shares one memory between E, F and G.
        uint8_t &memory = m_song->compatGxx ? c.memPorta : c.memPitch;
        if (v) memory = uint8_t(kSpeeds[std::min(v, 9)]);
        if (!first && c.portaTarget > 0) {
            const double units = memory * (c.portaTarget > c.freq ? 4 : -4);
            c.freq = glideToward(c.freq, c.portaTarget, slideFreq(c.freq, units));
        }
        break;
    }
    case VolCmd::Vibrato:
        if (first && v) c.vibDepth = v;
        c.vibPos += c.vibSpeed * 4;
        mod.pitchUnits += wave(c.vibWave, c.vibPos) * c.vibDepth * 4;
        break;
    default: break;
    }
    c.volume = std::clamp(c.volume, 0, 64);
}

void Player::runEffect(int index, Chan &c, int tick, TickMod &mod)
{
    const bool first = tick == 0;
    const int p = c.cell.param;
    const auto recall = [p](uint8_t &memory) {
        if (p) memory = uint8_t(p);
        return int(memory);
    };
    const auto vibrato = [&] {
        // Old effects: twice as deep, starting downwards, resting on first ticks.
        const bool old = m_song->oldEffects;
        const double depth = c.vibDepth * (c.vibFine ? 1 : 4) * (old ? -2 : 1);
        if (!(old && first)) c.vibPos += c.vibSpeed * 4;   // IT moves on before it reads
        mod.pitchUnits += wave(c.vibWave, c.vibPos) * depth;
    };
    const auto glide = [&](int amount) {
        if (first || c.portaTarget <= 0) return;
        const double units = amount * (c.portaTarget > c.freq ? 4 : -4);
        c.freq = glideToward(c.freq, c.portaTarget, slideFreq(c.freq, units));
    };

    switch (c.cell.effectLetter()) {
    case 'B':
        if (first) m_jumpOrder = p;
        break;
    case 'C':
        if (first) m_breakRow = p;
        break;
    case 'D':
        c.volume = std::clamp(c.volume + slideAmount(recall(c.memSlide), first), 0, 64);
        break;
    case 'E':
    case 'F': {
        const int amount = recall(c.memPitch);
        const int sign = c.cell.effectLetter() == 'F' ? 1 : -1;
        if (amount >= 0xF0) { if (first) c.freq = slideFreq(c.freq, sign * (amount & 15) * 4); }
        else if (amount >= 0xE0) { if (first) c.freq = slideFreq(c.freq, sign * (amount & 15)); }
        else if (!first) c.freq = slideFreq(c.freq, sign * amount * 4);
        break;
    }
    case 'G':
        glide(recall(m_song->compatGxx ? c.memPorta : c.memPitch));
        break;
    case 'H':
    case 'U':
        if (first) {
            if (p >> 4) c.vibSpeed = p >> 4;
            if (p & 15) c.vibDepth = p & 15;
            c.vibFine = c.cell.effectLetter() == 'U';
        }
        vibrato();
        break;
    case 'I': {
        // Old effects make both parts one tick longer.
        const int more = m_song->oldEffects ? 1 : 0;
        const int on = std::max(1, (recall(c.memTremor) >> 4) + more), off = std::max(1, (c.memTremor & 15) + more);
        if (c.tremorCount <= 0) {
            c.tremorOff = !c.tremorOff;
            c.tremorCount = c.tremorOff ? off : on;
        }
        --c.tremorCount;
        mod.mute = c.tremorOff;
        break;
    }
    case 'J': {
        const int a = recall(c.memArp);
        const int step = tick % 3;
        mod.semitones += step == 0 ? 0 : step == 1 ? a >> 4 : a & 15;
        break;
    }
    case 'K':
        vibrato();
        c.volume = std::clamp(c.volume + slideAmount(recall(c.memSlide), first), 0, 64);
        break;
    case 'L':
        glide(m_song->compatGxx ? c.memPorta : c.memPitch);
        c.volume = std::clamp(c.volume + slideAmount(recall(c.memSlide), first), 0, 64);
        break;
    case 'M':
        if (first && p <= 64) c.chanVol = p;
        break;
    case 'N':
        c.chanVol = std::clamp(c.chanVol + slideAmount(recall(c.memChanSlide), first), 0, 64);
        break;
    case 'O':
        if (first && p) c.memOffset = uint8_t(p);
        break;
    case 'P':
        // In panning slides the left digit moves left and the right digit right.
        c.pan = std::clamp(c.pan - slideAmount(recall(c.memPanSlide), first), 0.0, 64.0);
        break;
    case 'Q': {
        const int q = recall(c.memRetrig);
        const int every = std::max(1, q & 15);
        // Counts down to the next restart, across rows.
        if (first && isRealNote(c.cell.note)) { c.retrigCount = every; break; }
        if (c.retrigCount > 0 && --c.retrigCount > 0) break;
        c.retrigCount = every;
        static const int kAdd[16] = {0, -1, -2, -4, -8, -16, 0, 0, 0, 1, 2, 4, 8, 16, 0, 0};
        const int x = q >> 4;
        if (x == 6) c.volume = c.volume * 2 / 3;
        else if (x == 7) c.volume /= 2;
        else if (x == 14) c.volume = c.volume * 3 / 2;
        else if (x == 15) c.volume *= 2;
        else c.volume += kAdd[x];
        c.volume = std::clamp(c.volume, 0, 64);
        if (Voice *v = voiceOf(c)) {
            const Voice before = *v;
            kill(*v);
            const int slot = allocVoice();
            Voice &nv = m_voices[size_t(slot)];
            nv = before;
            nv.pos = 0;
            nv.dir = 1;
            nv.fresh = true;
            nv.age = ++m_age;
            nv.y1[0] = nv.y1[1] = nv.y2[0] = nv.y2[1] = 0;
            c.voice = slot;
        }
        break;
    }
    case 'R':
        if (first) {
            if (p >> 4) c.tremSpeed = p >> 4;
            if (p & 15) c.tremDepth = p & 15;
        }
        mod.volume += wave(c.tremWave, c.tremPos) * c.tremDepth * 2;
        if (!(first && m_song->oldEffects)) c.tremPos += c.tremSpeed * 4;
        break;
    case 'S':
        runSpecial(index, c, tick);
        break;
    case 'T': {
        const int t = p ? p : c.memTempo;
        if (!first && t < 0x20)
            m_tempo = std::clamp(m_tempo + ((t >> 4) ? (t & 15) : -(t & 15)), 32, 255);
        break;
    }
    case 'V':
        if (first && p <= 128) m_globalVol = p;
        break;
    case 'W':
        m_globalVol = std::clamp(m_globalVol + slideAmount(recall(c.memGlobalSlide), first), 0, 128);
        break;
    case 'X':
        if (first) { c.pan = p * 64.0 / 255.0; c.surround = false; }
        break;
    case 'Y':
        if (first) {
            if (p >> 4) c.panbSpeed = p >> 4;
            if (p & 15) c.panbDepth = p & 15;
        }
        mod.pan += wave(c.panbWave, c.panbPos) * c.panbDepth * 2;
        c.panbPos += c.panbSpeed;
        break;
    case 'Z':
        if (first)
            if (Voice *v = voiceOf(c)) {
                if (p < 0x80) v->cutoff = p;
                else if (p < 0x90) v->resonance = (p - 0x80) * 8;
            }
        break;
    default: break;
    }
}

void Player::runSpecial(int index, Chan &c, int tick)
{
    if (tick != 0) return;
    const int p = c.memS, x = p & 15;          // memS was set in prepareRowEffects
    Voice *v = voiceOf(c);
    switch (p >> 4) {
    case 0x1: c.glissando = x != 0; break;
    case 0x3: c.vibWave = x & 7; break;
    case 0x4: c.tremWave = x & 7; break;
    case 0x5: c.panbWave = x & 7; break;
    case 0x7:
        if (x <= 2) {
            for (Voice &o : m_voices)
                if (o.active && o.background && !o.dying && o.owner == index) {
                    if (x == 0) kill(o);
                    else if (x == 1) o.keyOff = true;
                    else o.fading = true;
                }
        } else if (x <= 6) c.nnaOverride = x - 3;
        else if (v && x <= 8) v->volEnvOn = x == 8;
        else if (v && x <= 10) v->panEnvOn = x == 10;
        else if (v && x <= 12) v->pitchEnvOn = x == 12;
        break;
    case 0x8: c.pan = x * 64.0 / 15.0; c.surround = false; break;
    case 0x9: if (x <= 1) c.surround = x == 1; break;
    case 0xA: c.offsetHigh = x; break;
    case 0xB:
        if (m_tick != 0) break;                // not again while a row repeats
        if (x == 0) c.loopRow = m_pos.row;
        else if (c.loopCount == 0) { c.loopCount = x; m_loopToRow = c.loopRow; }
        else if (--c.loopCount > 0) m_loopToRow = c.loopRow;
        else c.loopRow = m_pos.row + 1;
        break;
    default: break;                            // delays are handled elsewhere
    }
}

// =============================================================== voices ===

int Player::allocVoice()
{
    int quietest = -1, oldest = 0;
    float low = 1e9f;
    for (int i = 0; i < kMaxVoices; ++i) {
        const Voice &v = m_voices[size_t(i)];
        if (!v.active) return i;
        const float level = v.gainL * v.gainL + v.gainR * v.gainR;
        if ((v.background || v.dying) && level < low) { low = level; quietest = i; }
        if (v.age < m_voices[size_t(oldest)].age) oldest = i;
    }
    return quietest >= 0 ? quietest : oldest;
}

// A voice is never switched off in the middle of a wave, because that clicks.
// It fades over a few milliseconds instead (see mixVoice).
void Player::kill(Voice &v)
{
    if (v.fresh) { v.active = false; return; }
    v.dying = true;
    v.background = true;
    v.targetL = v.targetR = 0;
}

// Decide what happens to the note a channel was playing when a new one starts.
void Player::retireVoice(int index, const Chan &c, int instr, int sample, int note)
{
    for (Voice &v : m_voices) {
        if (!v.active || v.dying || v.owner != index) continue;
        const Instrument *old = instrument(v.instr);
        if (!old) { kill(v); continue; }
        const bool front = !v.background;
        v.background = true;

        // The duplicate check comes first: "is the same thing already ringing?"
        bool duplicate = false;
        if (v.instr == instr) {
            switch (old->dupCheck) {
            case DupCheck::Off: break;
            case DupCheck::Note: duplicate = v.key == note; break;
            case DupCheck::Sample: duplicate = v.sample == sample; break;
            case DupCheck::Instrument: duplicate = true; break;
            }
        }
        if (duplicate) {
            switch (old->dupAction) {
            case DupAction::Cut: kill(v); break;
            case DupAction::NoteOff: v.keyOff = true; break;
            case DupAction::Fade: v.fading = true; break;
            }
        } else if (front) {
            switch (c.nnaOverride >= 0 ? NewNoteAction(c.nnaOverride) : old->nna) {
            case NewNoteAction::Cut: kill(v); break;
            case NewNoteAction::Continue: break;
            case NewNoteAction::NoteOff: v.keyOff = true; break;
            case NewNoteAction::Fade: v.fading = true; break;
            }
        }
    }
}

void Player::startVoice(int index, Chan &c, int instr, int sample, int note, double freq)
{
    const Instrument &ins = *instrument(instr);
    EnvState carryVol, carryPan, carryPitch;
    if (const Voice *old = voiceOf(c))
        if (old->instr == instr) {
            if (ins.volEnv.carry) carryVol = old->volEnv;
            if (ins.panEnv.carry) carryPan = old->panEnv;
            if (ins.pitchEnv.carry) carryPitch = old->pitchEnv;
        }
    retireVoice(index, c, instr, sample, note);

    const int slot = allocVoice();
    Voice v;
    v.active = true;
    v.owner = index;
    v.instr = instr;
    v.sample = sample;
    v.key = note;
    v.age = ++m_age;
    v.volEnv = carryVol;
    v.panEnv = carryPan;
    v.pitchEnv = carryPitch;
    v.cutoff = ins.cutoff >= 0 ? ins.cutoff : 127;
    v.resonance = ins.resonance >= 0 ? ins.resonance : 0;
    if (ins.randomVolume) v.randVol = 1 + (random01() * 2 - 1) * ins.randomVolume / 100.0;
    if (ins.randomPanning) v.randPan = (random01() * 2 - 1) * ins.randomPanning;
    v.randPan += (note - 1 - ins.pitchPanCenter) * ins.pitchPanSep / 8.0;
    m_voices[size_t(slot)] = v;
    c.voice = slot;
    c.freq = freq;
}

void Player::applyVoiceState(const Chan &c, const TickMod &mod)
{
    Voice *v = voiceOf(c);
    if (!v) return;
    double freq = c.freq;
    if (c.glissando && c.portaTarget > 0) {
        // Snap a gliding note to whole semitones, measured from its target.
        const double semis = std::round(12 * std::log2(freq / c.portaTarget));
        freq = c.portaTarget * std::pow(2.0, semis / 12);
    }
    if (mod.semitones != 0) freq *= std::pow(2.0, mod.semitones / 12);
    if (mod.pitchUnits != 0) freq = slideFreq(freq, mod.pitchUnits);
    v->freq = freq;
    v->volume = std::clamp(c.volume + mod.volume, 0.0, 64.0) / 64 * c.chanVol / 64;
    v->pan = std::clamp(c.pan + mod.pan, 0.0, 64.0);
    v->surround = c.surround;
    v->tremorMute = mod.mute;
}

// Move an envelope one tick on and return its value at the current spot.
template <class State>
static double stepEnvelope(const Envelope &env, State &st, bool keyOff)
{
    const double value = env.valueAt(st.tick);
    const auto tickOf = [&env](int i) { return env.points[size_t(std::clamp(i, 0, int(env.points.size()) - 1))].tick; };
    int next = st.tick + 1;
    if (env.sustain && !keyOff) {
        if (next > tickOf(env.susEnd)) next = tickOf(env.susStart);
    } else if (env.loop) {
        if (next > tickOf(env.loopEnd)) next = tickOf(env.loopStart);
    } else if (next > env.length()) {
        next = env.length();
        st.ended = true;
    }
    st.tick = next;
    return value;
}

void Player::updateVoice(Voice &v)
{
    const Instrument *ins = instrument(v.instr);
    const bool channelGone = v.owner < kMaxChannels && v.owner >= m_song->numChannels();
    if (!ins || channelGone || v.sample >= int(ins->samples.size())) { kill(v); return; }
    const Sample &smp = ins->samples[size_t(v.sample)];

    double level = v.volume * v.randVol;
    if (ins->volEnv.enabled && v.volEnvOn) {
        level *= stepEnvelope(ins->volEnv, v.volEnv, v.keyOff) / 64.0;
        if (v.volEnv.ended) {
            if (ins->volEnv.points.back().value == 0) { kill(v); return; }
            v.fading = true;
        }
        if (v.keyOff && ins->volEnv.loop) v.fading = true;
    } else if (v.keyOff) {
        v.fading = true;
    }
    level *= v.fade;
    if (v.fading) v.fade -= ins->fadeOut / 1024.0;
    if (v.quickRelease > 0) v.fade -= v.quickRelease;
    if (v.fade <= 0) { v.fade = 0; kill(v); return; }

    double pan = v.pan + v.randPan;
    if (ins->panEnv.enabled && v.panEnvOn) {
        pan = std::clamp(pan, 0.0, 64.0);
        pan += stepEnvelope(ins->panEnv, v.panEnv, v.keyOff) * (32 - std::abs(pan - 32)) / 32;
    }
    pan = std::clamp(pan, 0.0, 64.0);

    double filterFactor = 1;
    if (ins->pitchEnv.enabled && v.pitchEnvOn) {
        const double e = stepEnvelope(ins->pitchEnv, v.pitchEnv, v.keyOff);
        if (ins->pitchEnvIsFilter) filterFactor = (e + 32) / 64;
        else v.freq *= std::pow(2.0, e / 24);  // each step is half a semitone
    }
    if (smp.vibDepth > 0 && smp.vibSpeed > 0) {
        v.vibDepth = std::min<double>(smp.vibDepth, v.vibDepth + (smp.vibRate ? smp.vibRate / 256.0 : smp.vibDepth));
        v.freq *= std::pow(2.0, wave(smp.vibWave, int(v.vibPos)) * v.vibDepth / 768);
        v.vibPos += smp.vibSpeed;
    }
    updateFilter(v, filterFactor);

    level *= smp.globalVolume / 64.0 * ins->globalVolume / 128.0;
    if (v.owner < kMaxChannels) level *= m_globalVol / 128.0;
    level *= m_song->mixVolume / 128.0;
    if (v.tremorMute) level = 0;
    if (v.owner < m_song->numChannels() && m_song->channels[size_t(v.owner)].muted) level = 0;

    const double width = m_song->separation / 128.0;
    const double side = (pan / 64 - 0.5) * width;
    v.targetL = float(level * (0.5 - side));
    v.targetR = float(level * (0.5 + side)) * (v.surround ? -1.0f : 1.0f);
}

void Player::updateFilter(Voice &v, double envFactor)
{
    const double cutoff = v.cutoff * envFactor;
    if (cutoff >= 126.9 && v.resonance == 0) { v.filterOn = false; return; }
    // Impulse Tracker's resonant low-pass filter.
    const double fc = 110.0 * std::pow(2.0, 0.25 + cutoff / 24.0);
    const double r = m_rate / (2 * kPi * fc);
    const double damp = std::pow(10.0, -(24.0 / 128.0) * v.resonance / 20.0);
    const double d = damp * r + damp - 1;
    const double e = r * r;
    v.fa = float(1 / (1 + d + e));
    v.fb0 = float((d + 2 * e) / (1 + d + e));
    v.fb1 = float(-e / (1 + d + e));
    v.filterOn = true;
}

// =============================================================== mixing ===

void Player::mixVoice(Voice &v, float *out, int frames)
{
    const Instrument *ins = instrument(v.instr);
    if (!ins || v.sample >= int(ins->samples.size()) || ins->samples[size_t(v.sample)].isEmpty()) {
        v.active = false;
        return;
    }
    const Sample &smp = ins->samples[size_t(v.sample)];
    const SampleData &data = *smp.data;
    const int total = data.frames(), nch = data.channels;
    const int16_t *pcm = data.pcm.data();
    const Loop *loop = (smp.sustain.active() && !v.keyOff) ? &smp.sustain
                       : smp.loop.active() ? &smp.loop : nullptr;
    const int loopStart = loop ? std::min(loop->start, total - 1) : 0;
    const int loopEnd = loop ? std::clamp(loop->end, loopStart + 1, total) : total;
    const int loopLen = loopEnd - loopStart;
    const bool pingPong = loop && loop->mode == LoopMode::PingPong;

    // Reads one frame, following loops when a neighbour lies past the end.
    const auto fetch = [&](int i, int ch) -> float {
        if (loop) {
            if (i >= loopEnd) {
                const int over = (i - loopEnd) % loopLen;
                i = pingPong ? loopEnd - 1 - over : loopStart + over;
            } else if (v.dir < 0 && i < loopStart) {
                i = std::min(loopEnd - 1, loopStart + (loopStart - 1 - i));
            }
        }
        if (i < 0 || i >= total) return 0;
        return pcm[size_t(i) * size_t(nch) + size_t(ch)] / 32768.0f;
    };

    const double step = v.freq / m_rate;
    // Volume changes glide over ~2 ms; dying voices fade out in ~4 ms.
    const float glide = 1.0f / std::max(1.0f, float(m_rate) * (v.dying ? 0.004f : 0.002f));
    if (v.fresh) {
        // A sound that begins at its start may begin at full level, so drum
        // hits stay sharp. Starting in the middle needs a tiny fade-in.
        if (v.pos == 0) { v.gainL = v.targetL; v.gainR = v.targetR; }
        else v.gainL = v.gainR = 0;
        v.fresh = false;
    }
    const float stepL = (v.targetL - v.gainL), stepR = (v.targetR - v.gainR);
    const float incL = stepL * glide, incR = stepR * glide;
    int ramp = (stepL != 0 || stepR != 0) ? int(1.0f / glide) : 0;
    float peak = 0;

    for (int n = 0; n < frames; ++n) {
        const int i = int(v.pos);
        const float f = float(v.pos - i);
        float s[2];
        const bool inside = i >= 1 && i + 2 < loopEnd && (v.dir > 0 || i > loopStart);
        for (int ch = 0; ch < nch; ++ch) {
            float a, b, c, d;
            if (inside) {
                const int16_t *q = pcm + size_t(i) * size_t(nch) + size_t(ch);
                a = q[-nch] / 32768.0f; b = q[0] / 32768.0f;
                c = q[nch] / 32768.0f;  d = q[2 * nch] / 32768.0f;
            } else {
                a = fetch(i - 1, ch); b = fetch(i, ch); c = fetch(i + 1, ch); d = fetch(i + 2, ch);
            }
            if (m_interp == Interpolation::Smooth) {
                const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2 * c - 0.5f * d;
                const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
                s[ch] = ((c3 * f + c2) * f + c1) * f + b;
            } else if (m_interp == Interpolation::Linear) {
                s[ch] = b + (c - b) * f;
            } else {
                s[ch] = b;
            }
            if (v.filterOn) {
                const float y = v.fa * s[ch] + v.fb0 * v.y1[ch] + v.fb1 * v.y2[ch];
                v.y2[ch] = v.y1[ch];
                v.y1[ch] = std::clamp(y, -4.0f, 4.0f);
                s[ch] = y;
            }
        }
        if (nch == 1) s[1] = s[0];
        if (ramp > 0) {
            v.gainL += incL;
            v.gainR += incR;
            if (--ramp == 0) {
                v.gainL = v.targetL;
                v.gainR = v.targetR;
                if (v.dying) { v.active = false; break; }
            }
        } else if (v.dying) {
            v.active = false;
            break;
        }
        const float l = s[0] * v.gainL, r = s[1] * v.gainR;
        out[2 * n] += l;
        out[2 * n + 1] += r;
        peak = std::max(peak, std::abs(l) + std::abs(r));

        v.pos += v.dir * step;
        if (v.dir > 0 && v.pos >= loopEnd) {
            if (!loop) { v.active = false; break; }
            if (pingPong) {
                const double over = std::fmod(v.pos - loopEnd, loopLen);
                v.pos = std::max<double>(loopStart, loopEnd - 1e-6 - over);
                v.dir = -1;
            } else {
                v.pos = loopStart + std::fmod(v.pos - loopStart, loopLen);
            }
        } else if (v.dir < 0 && v.pos < loopStart) {
            const double over = std::fmod(loopStart - v.pos, loopLen);
            v.pos = std::min<double>(loopEnd - 1e-6, loopStart + over);
            v.dir = 1;
        }
    }
    float &meter = m_peaks[size_t(v.owner)];
    meter = std::max(meter, peak * 128.0f / std::max(1, m_song->mixVolume));
}

// target(voice) is the buffer that a voice is added to.
template <class Target> void Player::mixVoices(int frames, Target target)
{
    int done = 0;
    while (done < frames) {
        if (m_tickRemain < 1) {
            processTick();
            m_tickRemain += m_rate * 2.5 / m_tempo;
        }
        const int n = std::min(frames - done, int(m_tickRemain));
        for (Voice &v : m_voices)
            if (v.active) mixVoice(v, target(v) + 2 * done, n);
        done += n;
        m_tickRemain -= n;
    }
}

void Player::renderParts(const std::vector<float *> &parts, int frames, const PartOf &partOf)
{
    for (float *p : parts) std::fill_n(p, size_t(frames) * 2, 0.0f);
    mixVoices(frames, [&](const Voice &v) { return parts[size_t(partOf(v.owner, v.instr))]; });
}

void Player::render(float *out, int frames)
{
    std::fill_n(out, size_t(frames) * 2, 0.0f);
    mixVoices(frames, [out](const Voice &) { return out; });
    // Loud peaks are rounded off gently instead of being chopped (clipping).
    for (int i = 0; i < frames * 2; ++i) {
        const float a = std::abs(out[i]);
        if (a > 0.8f) out[i] = std::copysign(0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f), out[i]);
    }
}

Player::Length Player::measure(const SongPtr &song)
{
    Player p;
    p.m_dry = true;
    p.setSong(song);
    p.setStopWhenLooping(true);
    p.resetPlayback();
    p.m_mode = PlayMode::Song;
    Length len;
    while (p.m_mode == PlayMode::Song && len.seconds < 24 * 3600) {
        if (p.m_needRow && !p.startRow()) break;
        for (int i = 0; i < song->numChannels(); ++i) p.runChannel(i);
        len.seconds += 2.5 / p.m_tempo;
        if (++p.m_tick >= p.m_rowTicks) p.advanceRow();
    }
    // "Loops" means the song jumps back by itself rather than running out.
    len.loops = p.m_looped && p.m_nextOrder < int(song->orders.size()) &&
                song->orders[size_t(p.m_nextOrder)] != kOrderEnd;
    return len;
}
