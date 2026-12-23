// Impulse Tracker modules (.it), reading and writing.
//
// This is the format to use for exchanging songs with OpenMPT and Schism
// Tracker. In .it files samples live in one shared list and instruments point
// into it; here each instrument owns its samples. Reading copies the pointers
// (sound data stays shared), writing puts identical samples back together.
#include "files.h"

#include <QBuffer>
#include <QDataStream>
#include <algorithm>
#include <cmath>
#include <map>

namespace Files {

// ============================================================== reading ===

namespace {

// Impulse Tracker 2.14 stores samples as differences packed into a varying
// number of bits. Three escape schemes signal a change of bit width.
class ItUnpacker {
public:
    ItUnpacker(ByteReader &in, bool is16, bool delta2) : m_in(in), m_16(is16), m_delta2(delta2) {}

    void unpack(int16_t *dst, int count, int stride)
    {
        const int blockLen = m_16 ? 0x4000 : 0x8000;
        const int full = m_16 ? 17 : 9, bits = m_16 ? 16 : 8;
        while (count > 0) {
            m_block = m_in.bytes(m_in.u16());
            m_bitPos = 0;
            int left = std::min(count, blockLen), width = full;
            count -= left;
            int d1 = 0, d2 = 0;
            while (left > 0) {
                if (width < 1 || width > full) throw QString("A compressed sample is damaged.");
                const int value = read(width);
                if (width < 7) {
                    if (value == 1 << (width - 1)) { change(width, read(m_16 ? 4 : 3) + 1); continue; }
                } else if (width < full) {
                    const int border = ((m_16 ? 0xFFFF : 0xFF) >> (full - width)) - (m_16 ? 8 : 4);
                    if (value > border && value <= border + (m_16 ? 16 : 8)) { change(width, value - border); continue; }
                } else if (value & (1 << (full - 1))) {
                    width = (value + 1) & 0xFF;
                    continue;
                }
                int v = value;
                if (width < bits) { if (v & (1 << (width - 1))) v -= 1 << width; }
                else v = m_16 ? int(int16_t(v)) : int(int8_t(v));
                d1 = m_16 ? int(int16_t(d1 + v)) : int(int8_t(d1 + v));
                d2 = m_16 ? int(int16_t(d2 + d1)) : int(int8_t(d2 + d1));
                const int out = m_delta2 ? d2 : d1;
                *dst = int16_t(m_16 ? out : out * 256);
                dst += stride;
                --left;
            }
        }
    }

private:
    static void change(int &width, int to) { width = to < width ? to : to + 1; }
    int read(int n)
    {
        int v = 0;
        for (int i = 0; i < n; ++i, ++m_bitPos) {
            const int byte = m_bitPos >> 3;
            if (byte >= m_block.size()) throw QString("A compressed sample is damaged.");
            v |= ((uint8_t(m_block[byte]) >> (m_bitPos & 7)) & 1) << i;
        }
        return v;
    }
    ByteReader &m_in;
    bool m_16, m_delta2;
    QByteArray m_block;
    int m_bitPos = 0;
};

Sample readItSample(ByteReader &in, quint32 offset, QStringList &warnings)
{
    Sample s;
    in.seek(offset);
    if (in.bytes(4) != "IMPS") return s;
    in.skip(13);
    s.globalVolume = std::min(in.u8(), 64);
    const int flags = in.u8();
    s.volume = std::min(in.u8(), 64);
    s.name = in.text(26);
    const int convert = in.u8();
    const int pan = in.u8();
    s.panning = (pan & 128) ? std::min(pan & 127, 64) : -1;
    const qint64 length = in.u32();
    s.loop.start = int(std::min<quint32>(in.u32(), 0x7FFFFFFF));
    s.loop.end = int(std::min<quint32>(in.u32(), 0x7FFFFFFF));
    s.c5speed = int(std::clamp<quint32>(in.u32(), 100, 10000000));
    s.sustain.start = int(std::min<quint32>(in.u32(), 0x7FFFFFFF));
    s.sustain.end = int(std::min<quint32>(in.u32(), 0x7FFFFFFF));
    const quint32 data = in.u32();
    s.vibSpeed = std::min(in.u8(), 64);
    s.vibDepth = std::min(in.u8(), 64);
    s.vibRate = in.u8();
    s.vibWave = in.u8() & 3;
    if (flags & 16) s.loop.mode = (flags & 64) ? LoopMode::PingPong : LoopMode::Forward;
    if (flags & 32) s.sustain.mode = (flags & 128) ? LoopMode::PingPong : LoopMode::Forward;
    if (!(flags & 1) || length <= 0) return s;

    const bool is16 = flags & 2, stereo = flags & 4, packed = flags & 8;
    const int nch = stereo ? 2 : 1;
    if (!packed && qint64(data) + length * nch * (is16 ? 2 : 1) > in.size()) {
        warnings << QString("Sample \"%1\" is cut off in the file and was left empty.").arg(s.name);
        return s;
    }
    // A packed sample of n values needs at least n/8 bytes: reject nonsense
    // lengths before reserving memory for them.
    if (packed && length / 8 > in.size()) return s;
    in.seek(data);
    auto d = std::make_shared<SampleData>();
    d->channels = nch;
    d->pcm.assign(size_t(length * nch), 0);
    try {
        for (int ch = 0; ch < nch; ++ch) {
            if (packed) {
                ItUnpacker(in, is16, convert & 4).unpack(d->pcm.data() + ch, int(length), nch);
                continue;
            }
            int last = 0;
            for (qint64 i = 0; i < length; ++i) {
                int v = is16 ? ((convert & 2) ? int16_t(in.u16be()) : in.s16()) : in.s8() * 256;
                if (!(convert & 1)) v = int16_t(v ^ 0x8000);
                if (convert & 4) v = last = int16_t(last + v);
                d->pcm[size_t(i * nch + ch)] = int16_t(v);
            }
        }
    } catch (const QString &) {
        warnings << QString("Sample \"%1\" is damaged; part of it may be silent.").arg(s.name);
    }
    s.data = d;
    s.clampLoops();
    return s;
}

Envelope readItEnvelope(ByteReader &in, int minValue, int *flagsOut = nullptr)
{
    Envelope e;
    const int flags = in.u8();
    const int count = std::min(in.u8(), kMaxEnvPoints);
    e.enabled = flags & 1;
    e.loop = flags & 2;
    e.sustain = flags & 4;
    e.carry = flags & 8;
    e.loopStart = in.u8();
    e.loopEnd = in.u8();
    e.susStart = in.u8();
    e.susEnd = in.u8();
    for (int i = 0; i < kMaxEnvPoints; ++i) {
        const int value = in.s8(), tick = in.u16();
        if (i < count) e.points.push_back({tick, value});
    }
    in.skip(1);
    e.sanitize(minValue, minValue == 0 ? 64 : 32);
    if (flagsOut) *flagsOut = flags;
    return e;
}

Cell decodeItCell(int note, int instr, int volpan, int cmd, int param)
{
    Cell c;
    if (note >= 0) c.note = note < 120 ? uint8_t(note + 1) : note == 255 ? kNoteOff : note == 254 ? kNoteCut : kNoteFade;
    if (instr > 0) c.instr = uint8_t(std::min(instr, kMaxInstruments));
    static const struct { int from, to; VolCmd cmd; } ranges[] = {
        {0, 64, VolCmd::Volume}, {65, 74, VolCmd::FineUp}, {75, 84, VolCmd::FineDown},
        {85, 94, VolCmd::SlideUp}, {95, 104, VolCmd::SlideDown}, {105, 114, VolCmd::PitchDown},
        {115, 124, VolCmd::PitchUp}, {128, 192, VolCmd::Panning}, {193, 202, VolCmd::TonePorta},
        {203, 212, VolCmd::Vibrato}};
    for (const auto &r : ranges)
        if (volpan >= r.from && volpan <= r.to) { c.volCmd = r.cmd; c.vol = uint8_t(volpan - r.from); }
    if (cmd > 0 && cmd <= 26) { c.effect = uint8_t(cmd); c.param = uint8_t(param); }
    return c;
}

} // namespace

Song readImpulseTracker(const QByteArray &bytes, QStringList &warnings)
{
    ByteReader in(bytes);
    in.seek(4);
    Song song;
    song.title = in.text(26);
    song.rowsPerBeat = in.u8();
    song.rowsPerBar = in.u8();
    if (!song.rowsPerBeat) song.rowsPerBeat = 4;
    if (!song.rowsPerBar) song.rowsPerBar = 16;
    const int orderCount = in.u16(), insCount = in.u16(), smpCount = in.u16(), patCount = in.u16();
    in.skip(2);
    const int compat = in.u16(), flags = in.u16(), special = in.u16();
    song.globalVolume = std::min(in.u8(), 128);
    song.mixVolume = std::min(in.u8(), 128);
    song.speed = std::max(1, in.u8());
    song.tempo = std::max(32, in.u8());
    song.separation = std::min(in.u8(), 128);
    in.skip(1);
    const int msgLength = in.u16();
    const quint32 msgOffset = in.u32();
    song.linearSlides = flags & 8;
    song.oldEffects = flags & 16;
    song.compatGxx = flags & 32;

    std::vector<ChannelInfo> channels(kMaxChannels);
    in.seek(0x40);
    for (ChannelInfo &c : channels) {
        const int pan = in.u8();
        c.muted = pan & 128;
        if ((pan & 127) == 100) c.surround = true;
        else c.panning = std::min(pan & 127, 64);
    }
    for (ChannelInfo &c : channels) c.volume = std::min(in.u8(), 64);
    for (int i = 0; i < orderCount; ++i) song.orders.push_back(uint8_t(in.u8()));
    while (!song.orders.empty() && song.orders.back() == kOrderEnd) song.orders.pop_back();

    std::vector<quint32> insOffsets, smpOffsets, patOffsets;
    for (int i = 0; i < insCount; ++i) insOffsets.push_back(in.u32());
    for (int i = 0; i < smpCount; ++i) smpOffsets.push_back(in.u32());
    for (int i = 0; i < patCount; ++i) patOffsets.push_back(in.u32());

    // OpenMPT keeps pattern and channel names in extra blocks right here.
    QStringList patternNames;
    try {
        if (special & 2) in.skip(in.u16() * 8);
        if ((flags & 0x80) || (special & 8)) in.skip(4896);
        if (in.bytes(4) == "PNAM") {
            const quint32 size = in.u32();
            for (quint32 i = 0; i < size / 32; ++i) patternNames << in.text(32);
            in.skip(size % 32);
        } else {
            in.skip(-4);
        }
        if (in.bytes(4) == "CNAM") {
            const quint32 size = in.u32();
            for (quint32 i = 0; i < size / 20 && i < kMaxChannels; ++i) channels[i].name = in.text(20);
        }
    } catch (const QString &) {}               // they are optional

    if ((special & 1) && msgLength > 0 && qint64(msgOffset) + msgLength <= bytes.size()) {
        QByteArray m = bytes.mid(int(msgOffset), msgLength);
        if (m.indexOf('\0') >= 0) m.truncate(m.indexOf('\0'));
        song.message = QString::fromLatin1(m.replace('\r', '\n'));
    }

    std::vector<Sample> samples;
    for (quint32 o : smpOffsets) samples.push_back(o ? readItSample(in, o, warnings) : Sample{});

    if (flags & 4) {
        if (insCount > kMaxInstruments) warnings << QString("Only the first %1 instruments were kept.").arg(kMaxInstruments);
        for (int n = 0; n < std::min(insCount, kMaxInstruments); ++n) {
            auto ins = std::make_shared<Instrument>();
            song.instruments.push_back(ins);
            in.seek(insOffsets[size_t(n)]);
            if (in.bytes(4) != "IMPI") continue;
            in.skip(13);
            if (compat >= 0x200) {
                ins->nna = NewNoteAction(in.u8() & 3);
                ins->dupCheck = DupCheck(in.u8() & 3);
                ins->dupAction = DupAction(std::min(in.u8(), 2));
                ins->fadeOut = std::min(in.u16(), 256);
                ins->pitchPanSep = std::clamp(in.s8(), -32, 32);
                ins->pitchPanCenter = std::min(in.u8(), 119);
                ins->globalVolume = std::min(in.u8(), 128);
                const int pan = in.u8();
                ins->panning = (pan & 128) ? -1 : std::min(pan, 64);
                ins->randomVolume = std::min(in.u8(), 100);
                ins->randomPanning = std::min(in.u8(), 64);
                in.skip(4);
                ins->name = in.text(26);
                const int cutoff = in.u8(), resonance = in.u8();
                ins->cutoff = (cutoff & 128) ? cutoff & 127 : -1;
                ins->resonance = (resonance & 128) ? resonance & 127 : -1;
                in.skip(4);
            } else {
                // Before version 2.00: one volume envelope, stored differently.
                Envelope &e = ins->volEnv;
                const int f = in.u8();
                e.enabled = f & 1; e.loop = f & 2; e.sustain = f & 4;
                e.loopStart = in.u8(); e.loopEnd = in.u8(); e.susStart = in.u8(); e.susEnd = in.u8();
                in.skip(2);
                ins->fadeOut = std::min(in.u16() * 2, 256);
                ins->nna = NewNoteAction(in.u8() & 3);
                ins->dupCheck = in.u8() ? DupCheck::Note : DupCheck::Off;
                in.skip(4);
                ins->name = in.text(26);
                in.skip(6);
            }
            std::map<int, int> local;          // file sample number -> our index
            for (int i = 0; i < kNumNotes; ++i) {
                const int note = std::min(in.u8(), 119), number = in.u8();
                int index = kMaxSamplesPerInstrument;  // "nothing here"
                if (number >= 1 && number <= int(samples.size())) {
                    const auto [it, fresh] = local.try_emplace(number, int(ins->samples.size()));
                    if (fresh && int(ins->samples.size()) < kMaxSamplesPerInstrument) ins->samples.push_back(samples[size_t(number - 1)]);
                    index = it->second;
                }
                ins->keymap[size_t(i)] = {uint8_t(note + 1), uint8_t(index)};
            }
            if (compat >= 0x200) {
                int pitchFlags = 0;
                ins->volEnv = readItEnvelope(in, 0);
                ins->panEnv = readItEnvelope(in, -32);
                ins->pitchEnv = readItEnvelope(in, -32, &pitchFlags);
                ins->pitchEnvIsFilter = pitchFlags & 128;
            } else {
                in.skip(200);
                for (int i = 0; i < kMaxEnvPoints; ++i) {
                    const int tick = in.u8(), value = in.u8();
                    if (tick == 255) break;
                    ins->volEnv.points.push_back({tick, value});
                }
                ins->volEnv.sanitize(0, 64);
            }
            if (ins->name.isEmpty() && !ins->samples.empty()) ins->name = ins->samples[0].name;
        }
    } else {
        // "Sample mode": every sample is played directly.
        if (smpCount > kMaxInstruments) warnings << QString("Only the first %1 samples were kept.").arg(kMaxInstruments);
        for (size_t i = 0; i < std::min(samples.size(), size_t(kMaxInstruments)); ++i) {
            auto ins = std::make_shared<Instrument>();
            ins->name = samples[i].name;
            ins->fadeOut = 256;
            if (!samples[i].isEmpty()) ins->samples.push_back(samples[i]);
            song.instruments.push_back(ins);
        }
    }

    // Patterns. First unpack at full width, then trim to the channels in use.
    int used = 0;
    if (patCount > kMaxPatterns) warnings << QString("Only the first %1 patterns were kept.").arg(kMaxPatterns);
    for (int n = 0; n < std::min(patCount, kMaxPatterns); ++n) {
        auto pat = std::make_shared<Pattern>(64, kMaxChannels);
        if (n < patternNames.size()) pat->name = patternNames[n];
        song.patterns.push_back(pat);
        if (!patOffsets[size_t(n)]) continue;
        in.seek(patOffsets[size_t(n)]);
        in.skip(2);
        const int rows = std::clamp(in.u16(), 1, kMaxRows);
        in.skip(4);
        pat->resize(rows, kMaxChannels);
        struct Last { int mask = 0, note = -1, instr = 0, vol = 255, cmd = 0, param = 0; };
        std::array<Last, kMaxChannels> last;
        for (int row = 0; row < rows;) {
            const int cv = in.u8();
            if (cv == 0) { ++row; continue; }
            const int ch = (cv - 1) & 63;
            Last &l = last[size_t(ch)];
            if (cv & 128) l.mask = in.u8();
            const int m = l.mask;
            if (m & 1) l.note = in.u8();
            if (m & 2) l.instr = in.u8();
            if (m & 4) l.vol = in.u8();
            if (m & 8) { l.cmd = in.u8(); l.param = in.u8(); }
            pat->at(row, ch) = decodeItCell((m & 0x11) ? l.note : -1, (m & 0x22) ? l.instr : 0, (m & 0x44) ? l.vol : 255,
                                            (m & 0x88) ? l.cmd : 0, (m & 0x88) ? l.param : 0);
            if (!pat->at(row, ch).isEmpty()) used = std::max(used, ch + 1);
        }
    }
    for (int i = 0; i < kMaxChannels; ++i)
        if (!channels[size_t(i)].name.isEmpty()) used = std::max(used, i + 1);
    used = std::max(used, 4);
    channels.resize(size_t(used));
    song.channels = channels;
    for (auto &p : song.patterns) p->resize(p->rows(), used);
    return song;
}

// ============================================================== writing ===

namespace {

class ByteWriter {
public:
    QByteArray data;
    void u8(int v) { data.append(char(v)); }
    void u16(int v) { u8(v & 255); u8(v >> 8 & 255); }
    void u32(quint32 v) { u16(int(v & 0xFFFF)); u16(int(v >> 16)); }
    void zeros(int n) { data.append(QByteArray(n, '\0')); }
    void text(const QString &s, int n) {
        QByteArray b = s.toLatin1().left(n - 1);
        data.append(b);
        zeros(n - b.size());
    }
    void patch32(int at, quint32 v) { for (int i = 0; i < 4; ++i) data[at + i] = char(v >> (8 * i) & 255); }
};

int encodeItVolume(const Cell &c)
{
    static const int base[] = {-1, 0, 128, 65, 75, 85, 95, 105, 115, 193, 203};
    return base[int(c.volCmd)] + (c.volCmd == VolCmd::None ? 0 : c.vol);
}

void writeItEnvelope(ByteWriter &w, const Envelope &e, int extraFlag = 0)
{
    w.u8((e.enabled ? 1 : 0) | (e.loop ? 2 : 0) | (e.sustain ? 4 : 0) | (e.carry ? 8 : 0) | extraFlag);
    // Impulse Tracker expects every envelope to have at least two points.
    std::vector<EnvPoint> pts = e.points;
    if (pts.empty()) pts = {{0, extraFlag || !e.enabled ? 0 : 64}};
    if (pts.size() == 1) pts.push_back({pts[0].tick + 10, pts[0].value});
    w.u8(int(pts.size()));
    w.u8(e.loopStart); w.u8(e.loopEnd); w.u8(e.susStart); w.u8(e.susEnd);
    for (size_t i = 0; i < size_t(kMaxEnvPoints); ++i) {
        w.u8(i < pts.size() ? pts[i].value : 0);
        w.u16(i < pts.size() ? pts[i].tick : 0);
    }
    w.u8(0);
}

bool sameSample(const Sample &a, const Sample &b)
{
    const auto sameLoop = [](const Loop &x, const Loop &y) { return x.mode == y.mode && x.start == y.start && x.end == y.end; };
    return a.data == b.data && a.name == b.name && a.c5speed == b.c5speed && a.volume == b.volume &&
           a.globalVolume == b.globalVolume && a.panning == b.panning && sameLoop(a.loop, b.loop) &&
           sameLoop(a.sustain, b.sustain) && a.vibSpeed == b.vibSpeed && a.vibDepth == b.vibDepth &&
           a.vibRate == b.vibRate && a.vibWave == b.vibWave;
}

} // namespace

QByteArray toImpulseTracker(const Song &song, QStringList *warnings)
{
    const auto warn = [&](const QString &s) { if (warnings) *warnings << s; };

    // Gather the instruments' samples into the single list .it files use.
    std::vector<Sample> samples;
    std::vector<std::vector<int>> numbers;     // [instrument][sample] -> 1-based number
    for (const auto &ins : song.instruments) {
        numbers.emplace_back();
        for (const Sample &s : ins->samples) {
            const auto it = std::find_if(samples.begin(), samples.end(), [&](const Sample &o) { return sameSample(o, s); });
            const int index = int(it - samples.begin());
            if (it == samples.end()) samples.push_back(s);
            numbers.back().push_back(index + 1);
        }
    }
    if (samples.size() > 99) {
        warn(QString("The .it format holds at most 99 samples and this song has %1. The extra ones were left out.").arg(samples.size()));
        samples.resize(99);
    }

    ByteWriter w;
    w.data.append("IMPM");
    w.text(song.title, 26);
    w.u8(std::min(song.rowsPerBeat, 255));
    w.u8(std::min(song.rowsPerBar, 255));
    const int orders = int(song.orders.size()) + 1;
    w.u16(orders);
    w.u16(int(song.instruments.size()));
    w.u16(int(samples.size()));
    w.u16(int(song.patterns.size()));
    w.u16(0x0214);
    w.u16(0x0214);
    w.u16(1 | 4 | (song.linearSlides ? 8 : 0) | (song.oldEffects ? 16 : 0) | (song.compatGxx ? 32 : 0));
    const QByteArray message = song.message.toLatin1().replace('\n', '\r').left(7999);
    w.u16((message.isEmpty() ? 0 : 1) | 4);
    w.u8(song.globalVolume);
    w.u8(song.mixVolume);
    w.u8(song.speed);
    w.u8(song.tempo);
    w.u8(song.separation);
    w.u8(0);
    w.u16(message.isEmpty() ? 0 : message.size() + 1);
    const int messagePointer = w.data.size();
    w.u32(0);
    w.u32(0);
    for (int i = 0; i < kMaxChannels; ++i) {
        if (i >= song.numChannels()) { w.u8(32 | 128); continue; }
        const ChannelInfo &c = song.channels[size_t(i)];
        w.u8((c.surround ? 100 : c.panning) | (c.muted ? 128 : 0));
    }
    for (int i = 0; i < kMaxChannels; ++i) w.u8(i < song.numChannels() ? song.channels[size_t(i)].volume : 64);
    for (uint8_t o : song.orders) w.u8(o);
    w.u8(kOrderEnd);
    const int insTable = w.data.size();
    w.zeros(int(song.instruments.size()) * 4);
    const int smpTable = w.data.size();
    w.zeros(int(samples.size()) * 4);
    const int patTable = w.data.size();
    w.zeros(int(song.patterns.size()) * 4);

    const bool patNames = std::any_of(song.patterns.begin(), song.patterns.end(), [](const auto &p) { return !p->name.isEmpty(); });
    const bool chNames = std::any_of(song.channels.begin(), song.channels.end(), [](const ChannelInfo &c) { return !c.name.isEmpty(); });
    if (patNames) {
        w.data.append("PNAM");
        w.u32(quint32(song.patterns.size() * 32));
        for (const auto &p : song.patterns) w.text(p->name, 32);
    }
    if (chNames) {
        w.data.append("CNAM");
        w.u32(quint32(song.channels.size() * 20));
        for (const ChannelInfo &c : song.channels) w.text(c.name, 20);
    }
    if (!message.isEmpty()) {
        w.patch32(messagePointer, quint32(w.data.size()));
        w.data.append(message);
        w.u8(0);
    }

    for (size_t n = 0; n < song.instruments.size(); ++n) {
        const Instrument &ins = *song.instruments[n];
        w.patch32(insTable + int(n) * 4, quint32(w.data.size()));
        w.data.append("IMPI");
        w.zeros(13);
        w.u8(int(ins.nna));
        w.u8(int(ins.dupCheck));
        w.u8(int(ins.dupAction));
        w.u16(ins.fadeOut);
        w.u8(ins.pitchPanSep);
        w.u8(ins.pitchPanCenter);
        w.u8(ins.globalVolume);
        w.u8(ins.panning < 0 ? 32 | 128 : ins.panning);
        w.u8(ins.randomVolume);
        w.u8(ins.randomPanning);
        w.u16(0x0214);
        w.u8(int(ins.samples.size()));
        w.u8(0);
        w.text(ins.name, 26);
        w.u8(ins.cutoff < 0 ? 0 : ins.cutoff | 128);
        w.u8(ins.resonance < 0 ? 0 : ins.resonance | 128);
        w.u32(0);
        for (const KeyMapEntry &k : ins.keymap) {
            const int number = k.sample < numbers[n].size() ? numbers[n][k.sample] : 0;
            w.u8(k.note - 1);
            w.u8(number <= 99 ? number : 0);
        }
        writeItEnvelope(w, ins.volEnv);
        writeItEnvelope(w, ins.panEnv);
        writeItEnvelope(w, ins.pitchEnv, ins.pitchEnvIsFilter ? 128 : 0);
        w.zeros(4);
    }

    std::vector<int> dataPointers;
    for (size_t n = 0; n < samples.size(); ++n) {
        const Sample &s = samples[n];
        w.patch32(smpTable + int(n) * 4, quint32(w.data.size()));
        const bool stereo = s.data && s.data->channels == 2;
        const auto on = [](const Loop &l, int bit, int pingpong) {
            return (l.active() ? bit : 0) | (l.active() && l.mode == LoopMode::PingPong ? pingpong : 0);
        };
        w.data.append("IMPS");
        w.zeros(13);
        w.u8(s.globalVolume);
        w.u8((s.isEmpty() ? 0 : 1) | 2 | (stereo ? 4 : 0) | on(s.loop, 16, 64) | on(s.sustain, 32, 128));
        w.u8(s.volume);
        w.text(s.name, 26);
        w.u8(1);
        w.u8(s.panning < 0 ? 32 : s.panning | 128);
        w.u32(quint32(s.frames()));
        w.u32(quint32(s.loop.start));
        w.u32(quint32(s.loop.end));
        w.u32(quint32(s.c5speed));
        w.u32(quint32(s.sustain.start));
        w.u32(quint32(s.sustain.end));
        dataPointers.push_back(w.data.size());
        w.u32(0);
        w.u8(s.vibSpeed); w.u8(s.vibDepth); w.u8(s.vibRate); w.u8(s.vibWave);
    }

    bool longPatterns = false;
    for (size_t n = 0; n < song.patterns.size(); ++n) {
        const Pattern &p = *song.patterns[n];
        longPatterns |= p.rows() > 200;
        w.patch32(patTable + int(n) * 4, quint32(w.data.size()));
        ByteWriter body;
        for (int r = 0; r < p.rows(); ++r) {
            for (int c = 0; c < p.channels(); ++c) {
                const Cell &x = p.at(r, c);
                const int vol = encodeItVolume(x);
                const int mask = (x.note ? 1 : 0) | (x.instr ? 2 : 0) | (vol >= 0 ? 4 : 0) | (x.effect ? 8 : 0);
                if (!mask) continue;
                body.u8((c + 1) | 128);
                body.u8(mask);
                if (mask & 1) body.u8(isRealNote(x.note) ? x.note - 1 : x.note);
                if (mask & 2) body.u8(x.instr);
                if (mask & 4) body.u8(vol);
                if (mask & 8) { body.u8(x.effect); body.u8(x.param); }
            }
            body.u8(0);
        }
        w.u16(body.data.size());
        w.u16(p.rows());
        w.u32(0);
        w.data.append(body.data);
        if (body.data.size() > 0xFFFF)
            warn(QString("Pattern %1 is too big for the .it format and may not load elsewhere.").arg(n));
    }
    if (longPatterns) warn("Patterns longer than 200 rows may not open in Impulse Tracker and Schism Tracker (OpenMPT is fine).");

    for (size_t n = 0; n < samples.size(); ++n) {
        if (samples[n].isEmpty()) continue;
        const SampleData &d = *samples[n].data;
        w.patch32(dataPointers[n], quint32(w.data.size()));
        for (int ch = 0; ch < d.channels; ++ch)
            for (int i = 0; i < d.frames(); ++i) w.u16(d.pcm[size_t(i * d.channels + ch)]);
    }
    return w.data;
}

} // namespace Files
