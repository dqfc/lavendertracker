// Readers for the other classic tracker formats: FastTracker 2 (.xm), Scream
// Tracker 3 (.s3m) and ProTracker (.mod). Their effects are translated to the
// Impulse Tracker letters that Lavender Tracker uses.
#include "files.h"

#include <algorithm>
#include <cmath>

namespace Files {

namespace {

// "12" typed as a decimal row number is stored as 0x12 in these formats.
int fromBcd(int v) { return (v >> 4) * 10 + (v & 15); }

// The effects of .mod files, which .xm files extended (numbers above 15).
void setClassicEffect(Cell &c, int fx, int p, bool isMod)
{
    const int x = p >> 4, y = p & 15;
    switch (fx) {
    case 0x0: if (p) c.setEffect('J', isMod ? p : y << 4 | x); break;   // FastTracker plays them backwards
    case 0x1: if (p || !isMod) c.setEffect('F', std::min(p, 0xDF)); break;
    case 0x2: if (p || !isMod) c.setEffect('E', std::min(p, 0xDF)); break;
    case 0x3: c.setEffect('G', p); break;
    case 0x4: c.setEffect('H', p); break;
    case 0x5:
    case 0x6:
        if (isMod && !p) c.setEffect(fx == 5 ? 'G' : 'H', 0);
        else c.setEffect(fx == 5 ? 'L' : 'K', x ? x << 4 : y);
        break;
    case 0x7: c.setEffect('R', x << 4 | std::min(y * 2, 15)); break;    // twice as deep there
    case 0x8: c.setEffect('X', p); break;
    case 0x9: c.setEffect('O', p); break;
    case 0xA:
        // A slide of 15 would mean "fine" in the other notation, so use 14.
        if (p || !isMod) c.setEffect('D', x ? std::min(x, 14) << 4 : std::min(y, 14));
        break;
    case 0xB: c.setEffect('B', p); break;
    case 0xC:
        if (c.volCmd == VolCmd::None || c.volCmd == VolCmd::Volume) { c.volCmd = VolCmd::Volume; c.vol = uint8_t(std::min(p, 64)); }
        break;
    case 0xD: c.setEffect('C', fromBcd(p)); break;
    case 0xE:
        switch (x) {
        case 0x1: c.setEffect('F', 0xF0 | y); break;
        case 0x2: c.setEffect('E', 0xF0 | y); break;
        case 0x3: c.setEffect('S', 0x10 | y); break;
        case 0x4: c.setEffect('S', 0x30 | (y & 3)); break;
        case 0x6: c.setEffect('S', 0xB0 | y); break;
        case 0x7: c.setEffect('S', 0x40 | (y & 3)); break;
        case 0x8: c.setEffect('S', 0x80 | y); break;
        case 0x9: if (y) c.setEffect('Q', y); break;
        case 0xA: if (y) c.setEffect('D', y << 4 | 0xF); break;
        case 0xB: if (y) c.setEffect('D', 0xF0 | y); break;
        case 0xC: if (y) c.setEffect('S', 0xC0 | y); else c.note = c.note ? c.note : kNoteCut; break;
        case 0xD: if (y) c.setEffect('S', 0xD0 | y); break;
        case 0xE: c.setEffect('S', 0xE0 | y); break;
        default: break;
        }
        break;
    case 0xF: if (p) c.setEffect(p < 0x20 ? 'A' : 'T', p); break;
    case 16: c.setEffect('V', std::min(p, 64) * 2); break;
    case 17: c.setEffect('W', x ? std::min(x * 2, 14) << 4 : std::min(y * 2, 14)); break;
    case 20: if (!c.note) c.note = kNoteOff; break;
    case 25: c.setEffect('P', x ? std::min(x, 14) : std::min(y, 14) << 4); break;
    case 27: c.setEffect('Q', p); break;
    case 29: c.setEffect('I', p); break;
    case 33:
        if (x == 1) c.setEffect('F', 0xE0 | y);
        else if (x == 2) c.setEffect('E', 0xE0 | y);
        break;
    default: break;
    }
}

std::shared_ptr<Instrument> singleSampleInstrument(const Sample &s)
{
    auto ins = std::make_shared<Instrument>();
    ins->name = s.name;
    ins->fadeOut = 256;
    if (!s.isEmpty()) ins->samples.push_back(s);
    return ins;
}

void trimOrders(Song &song)
{
    while (song.orders.size() > 1 && song.orders.back() == kOrderEnd) song.orders.pop_back();
}

} // namespace

// ================================================================= .mod ===

Song readProTracker(const QByteArray &bytes, QStringList &)
{
    ByteReader in(bytes);
    in.seek(1080);
    const QByteArray tag = in.bytes(4);
    int nch = 0;
    if (tag == "M.K." || tag == "M!K!" || tag == "FLT4" || tag == "4CHN" || tag == "N.T.") nch = 4;
    else if (tag.mid(1) == "CHN" && tag[0] >= '1' && tag[0] <= '9') nch = tag[0] - '0';
    else if ((tag.mid(2) == "CH" || tag.mid(2) == "CN") && tag.left(2).toInt() > 0) nch = tag.left(2).toInt();
    else if (tag == "CD81" || tag == "OKTA") nch = 8;
    if (nch < 1 || nch > kMaxChannels)
        throw QString("This does not look like a song file. Lavender Tracker can open .lavender, .it, .xm, .s3m and .mod files.");

    in.seek(0);
    Song song;
    song.oldEffects = true;                    // vibrato and tremor as in those days
    song.linearSlides = false;
    song.title = in.text(20);
    std::vector<int> lengths;
    std::vector<Sample> samples;
    for (int i = 0; i < 31; ++i) {
        Sample s;
        s.name = in.text(22);
        lengths.push_back(in.u16be() * 2);
        const int fine = in.u8() & 15;
        s.c5speed = int(std::lround(8363 * std::pow(2.0, (fine > 7 ? fine - 16 : fine) / 96.0)));
        s.volume = std::min(in.u8(), 64);
        const int start = in.u16be() * 2, length = in.u16be() * 2;
        if (length > 2) s.loop = {LoopMode::Forward, start, start + length};
        samples.push_back(s);
    }
    const int orders = std::clamp(in.u8(), 1, 128);
    in.skip(1);
    int patterns = 0;
    for (int i = 0; i < 128; ++i) {
        const int o = in.u8();
        if (i < orders) song.orders.push_back(uint8_t(o));
        patterns = std::max(patterns, o + 1);
    }
    patterns = std::min(patterns, 128);
    song.channels.resize(size_t(nch));
    // The Amiga wired channels hard left, right, right, left. That is tiring
    // on headphones, so bring them closer to the middle.
    for (int i = 0; i < nch; ++i) song.channels[size_t(i)].panning = (i % 4 == 0 || i % 4 == 3) ? 16 : 48;

    in.seek(1084);
    for (int n = 0; n < patterns; ++n) {
        auto pat = std::make_shared<Pattern>(64, nch);
        song.patterns.push_back(pat);
        for (int r = 0; r < 64; ++r)
            for (int ch = 0; ch < nch; ++ch) {
                const int a = in.u8(), b = in.u8(), c = in.u8(), d = in.u8();
                Cell &x = pat->at(r, ch);
                const int period = (a & 15) << 8 | b;
                if (period) x.note = uint8_t(std::clamp(int(std::lround(12 * std::log2(428.0 / period))) + kNoteMiddleC, 1, 120));
                x.instr = uint8_t((a & 0xF0) | c >> 4);
                if (x.instr > 31) x.instr = 0;
                setClassicEffect(x, c & 15, d, true);
            }
    }
    for (int i = 0; i < 31; ++i) {
        Sample &s = samples[size_t(i)];
        const int available = std::min(lengths[size_t(i)], in.size() - in.pos());
        if (available > 2) {
            const QByteArray raw = in.bytes(available);
            std::vector<int16_t> pcm(size_t(raw.size()));
            for (int k = 0; k < raw.size(); ++k) pcm[size_t(k)] = int16_t(int8_t(raw[k]) * 256);
            auto d = std::make_shared<SampleData>();
            d->pcm = std::move(pcm);
            s.data = d;
        }
        s.clampLoops();
        song.instruments.push_back(singleSampleInstrument(s));
    }
    trimOrders(song);
    return song;
}

// ================================================================= .s3m ===

Song readScreamTracker(const QByteArray &bytes, QStringList &warnings)
{
    ByteReader in(bytes);
    Song song;
    song.oldEffects = true;                    // vibrato and tremor as in those days
    song.linearSlides = false;
    song.title = in.text(28);
    in.seek(32);
    const int orders = in.u16(), instruments = in.u16(), patterns = in.u16();
    in.skip(4);
    const bool isSigned = in.u16() == 1;
    in.seek(48);
    song.globalVolume = std::min(in.u8() * 2, 128);
    song.speed = std::max(1, in.u8());
    song.tempo = std::max(32, in.u8());
    const int master = in.u8();
    const bool stereo = master & 128;
    in.skip(1);
    const bool hasPanning = in.u8() == 252;
    in.seek(64);
    std::vector<int> settings;
    int nch = 0;
    for (int i = 0; i < 32; ++i) {
        settings.push_back(in.u8());
        if ((settings.back() & 127) < 16) nch = i + 1;
    }
    nch = std::max(nch, 1);
    song.channels.resize(size_t(nch));
    for (int i = 0; i < nch; ++i) {
        const int v = settings[size_t(i)];
        song.channels[size_t(i)].muted = v & 128;
        song.channels[size_t(i)].panning = !stereo ? 32 : (v & 127) < 8 ? 14 : 50;
    }
    for (int i = 0; i < orders; ++i) song.orders.push_back(uint8_t(in.u8()));
    std::vector<int> insPointers, patPointers;
    for (int i = 0; i < instruments; ++i) insPointers.push_back(in.u16() * 16);
    for (int i = 0; i < patterns; ++i) patPointers.push_back(in.u16() * 16);
    if (hasPanning)
        for (int i = 0; i < 32; ++i) {
            const int v = in.u8();
            if ((v & 32) && i < nch) song.channels[size_t(i)].panning = (v & 15) * 64 / 15;
        }

    for (int i = 0; i < std::min(instruments, kMaxInstruments); ++i) {
        Sample s;
        in.seek(insPointers[size_t(i)]);
        const int type = in.u8();
        in.skip(12);
        const int hi = in.u8(), lo = in.u16();
        const qint64 data = qint64(hi << 16 | lo) * 16;
        const qint64 length = in.u32();
        const quint32 start = in.u32(), end = in.u32();
        s.volume = std::min(in.u8(), 64);
        in.skip(2);
        const int flags = in.u8();
        s.c5speed = int(std::clamp<quint32>(in.u32(), 100, 10000000));
        in.skip(12);
        s.name = in.text(28);
        if (type > 1) warnings << QString("Instrument \"%1\" uses the AdLib synthesizer chip, which is not supported, so it is silent.").arg(s.name);
        const bool is16 = flags & 4, isStereo = flags & 2;
        const int nchan = isStereo ? 2 : 1;
        const qint64 size = length * nchan * (is16 ? 2 : 1);
        if (type == 1 && length > 0 && data + size <= in.size()) {
            auto d = std::make_shared<SampleData>();
            d->channels = nchan;
            d->pcm.resize(size_t(length * nchan));
            in.seek(data);
            for (int ch = 0; ch < nchan; ++ch)
                for (qint64 k = 0; k < length; ++k) {
                    int v = is16 ? in.u16() : in.u8() << 8;
                    if (!isSigned) v ^= 0x8000;
                    d->pcm[size_t(k * nchan + ch)] = int16_t(v);
                }
            s.data = d;
        } else if (type == 1 && length > 0) {
            warnings << QString("Sample \"%1\" is cut off in the file and was left empty.").arg(s.name);
        }
        if (flags & 1) s.loop = {LoopMode::Forward, int(std::min<quint32>(start, 0x7FFFFFFF)), int(std::min<quint32>(end, 0x7FFFFFFF))};
        s.clampLoops();
        song.instruments.push_back(singleSampleInstrument(s));
    }

    for (int n = 0; n < std::min(patterns, kMaxPatterns); ++n) {
        auto pat = std::make_shared<Pattern>(64, nch);
        song.patterns.push_back(pat);
        if (!patPointers[size_t(n)]) continue;
        in.seek(patPointers[size_t(n)]);
        in.skip(2);
        for (int row = 0; row < 64 && !in.atEnd();) {
            const int b = in.u8();
            if (!b) { ++row; continue; }
            Cell c;
            if (b & 32) {
                const int note = in.u8(), instr = in.u8();
                if (note == 254) c.note = kNoteCut;
                else if (note != 255) c.note = uint8_t(std::clamp((note >> 4) * 12 + (note & 15) + 13, 1, 120));
                c.instr = uint8_t(instr <= kMaxInstruments ? instr : 0);
            }
            if (b & 64) {
                const int v = in.u8();
                if (v <= 64) { c.volCmd = VolCmd::Volume; c.vol = uint8_t(v); }
                else if (v >= 128 && v <= 192) { c.volCmd = VolCmd::Panning; c.vol = uint8_t(v - 128); }
            }
            if (b & 128) {
                const int cmd = in.u8();
                int p = in.u8();
                if (cmd >= 1 && cmd <= 26) {
                    const char letter = char('A' + cmd - 1);
                    if (letter == 'C') p = fromBcd(p);
                    if (letter == 'V') p = std::min(p * 2, 128);
                    if (letter == 'X' && p == 0xA4) c.setEffect('S', 0x91);
                    else c.setEffect(letter, letter == 'X' ? std::min(p * 2, 255) : p);
                }
            }
            if ((b & 31) < nch) pat->at(row, b & 31) = c;
        }
    }
    trimOrders(song);
    return song;
}

// ================================================================== .xm ===

namespace {

Envelope makeXmEnvelope(const std::vector<int> &raw, int count, int sus, int loopStart, int loopEnd, int type, int offset)
{
    Envelope e;
    for (int i = 0; i < std::min(count, 12); ++i)
        e.points.push_back({raw[size_t(i * 2)], raw[size_t(i * 2 + 1)] + offset});
    e.enabled = type & 1;
    e.sustain = type & 2;
    e.loop = type & 4;
    e.susStart = e.susEnd = sus;
    e.loopStart = loopStart;
    e.loopEnd = loopEnd;
    e.sanitize(offset, 64 + offset);
    return e;
}

void setXmVolume(Cell &c, int v)
{
    const int n = v & 15, small = std::min(n, 9);
    const auto set = [&c](VolCmd cmd, int value) { c.volCmd = cmd; c.vol = uint8_t(value); };
    if (v >= 0x10 && v <= 0x50) set(VolCmd::Volume, v - 0x10);
    else switch (v >> 4) {
    case 0x6: set(VolCmd::SlideDown, small); break;
    case 0x7: set(VolCmd::SlideUp, small); break;
    case 0x8: set(VolCmd::FineDown, small); break;
    case 0x9: set(VolCmd::FineUp, small); break;
    case 0xB: set(VolCmd::Vibrato, small); break;
    case 0xC: set(VolCmd::Panning, n * 64 / 15); break;
    case 0xF: {
        static const int speeds[10] = {0, 1, 4, 8, 16, 32, 64, 96, 128, 255};
        int best = 0;
        for (int i = 1; i < 10; ++i)
            if (std::abs(speeds[i] - n * 16) < std::abs(speeds[best] - n * 16)) best = i;
        set(VolCmd::TonePorta, best);
        break;
    }
    default: break;
    }
}

} // namespace

Song readFastTracker(const QByteArray &bytes, QStringList &warnings)
{
    ByteReader in(bytes);
    in.seek(17);
    Song song;
    song.oldEffects = true;                    // vibrato and tremor as in those days
    song.title = in.text(20);
    in.skip(21);
    const int version = in.u16();
    if (version < 0x0104) throw QString("This .xm file uses a very old version of the format that is not supported.");
    const qint64 headerStart = in.pos();
    const qint64 headerSize = in.u32();
    const int orders = in.u16();
    in.skip(2);
    const int nch = in.u16(), patterns = in.u16();
    int instruments = in.u16();
    song.linearSlides = in.u16() & 1;
    song.speed = std::clamp(in.u16(), 1, 255);
    song.tempo = std::clamp(in.u16(), 32, 255);
    if (nch < 1 || nch > kMaxChannels) throw QString("The file is damaged: it has %1 channels.").arg(nch);
    song.channels.resize(size_t(nch));
    for (int i = 0; i < std::min(orders, 256); ++i) song.orders.push_back(uint8_t(in.u8()));

    in.seek(headerStart + headerSize);
    for (int n = 0; n < patterns; ++n) {
        const qint64 start = in.pos();
        const qint64 size = in.u32();
        in.skip(1);
        const int rows = std::clamp(in.u16(), 1, kMaxRows), packed = in.u16();
        in.seek(start + size);
        const qint64 end = in.pos() + packed;
        auto pat = std::make_shared<Pattern>(rows, nch);
        for (int r = 0; r < rows && in.pos() < end; ++r)
            for (int ch = 0; ch < nch && in.pos() < end; ++ch) {
                int mask = in.u8(), note = 0;
                if (mask & 128) { if (mask & 1) note = in.u8(); }
                else { note = mask; mask = 0xFE; }
                Cell c;
                if (note == 97) c.note = kNoteOff;
                else if (note >= 1 && note <= 96) c.note = uint8_t(note + 12);
                if (mask & 2) c.instr = uint8_t(in.u8());
                if (c.instr > kMaxInstruments) c.instr = 0;
                if (mask & 4) setXmVolume(c, in.u8());
                const int fx = (mask & 8) ? in.u8() : 0;
                const int param = (mask & 16) ? in.u8() : 0;
                if (mask & 24) setClassicEffect(c, fx, param, false);
                pat->at(r, ch) = c;
            }
        in.seek(end);
        if (n < kMaxPatterns) song.patterns.push_back(pat);
    }
    if (patterns > kMaxPatterns) warnings << QString("Only the first %1 patterns were kept.").arg(kMaxPatterns);
    // Orders may name patterns that were never saved because they are empty.
    for (uint8_t o : song.orders)
        while (o >= song.patterns.size() && song.patterns.size() < size_t(kMaxPatterns))
            song.patterns.push_back(std::make_shared<Pattern>(64, nch));

    for (int n = 0; n < instruments; ++n) {
        // Some files end before all the instruments they promise. What is there can still be played.
        if (in.size() - in.pos() < 29) {
            warnings << QString("The file ends early: %1 of its %2 instruments are missing.").arg(instruments - n).arg(instruments);
            instruments = n;
            break;
        }
        auto ins = std::make_shared<Instrument>();
        const qint64 start = in.pos();
        const qint64 size = in.u32();
        ins->name = in.text(22);
        in.skip(1);
        const int count = in.u16();
        if (count > 0) {
            in.skip(4);
            for (int i = 0; i < 96; ++i) ins->keymap[size_t(i + 12)].sample = uint8_t(in.u8());
            for (int i = 0; i < 12; ++i) ins->keymap[size_t(i)].sample = ins->keymap[12].sample;
            for (int i = 108; i < kNumNotes; ++i) ins->keymap[size_t(i)].sample = ins->keymap[107].sample;
            std::vector<int> vol, pan;
            for (int i = 0; i < 24; ++i) vol.push_back(in.u16());
            for (int i = 0; i < 24; ++i) pan.push_back(in.u16());
            int b[14];
            for (int &v : b) v = in.u8();
            ins->volEnv = makeXmEnvelope(vol, b[0], b[2], b[3], b[4], b[8], 0);
            ins->panEnv = makeXmEnvelope(pan, b[1], b[5], b[6], b[7], b[9], -32);
            ins->fadeOut = ins->volEnv.enabled ? std::min(in.u16() / 32, 256) : 256;
            in.seek(start + size);

            struct Header { qint64 length; bool is16, stereo; };
            std::vector<Header> headers;
            for (int i = 0; i < count; ++i) {
                Sample s;
                Header h{};
                h.length = in.u32();
                const quint32 loopStart = in.u32(), loopLength = in.u32();
                s.volume = std::min(in.u8(), 64);
                const int fine = in.s8(), type = in.u8();
                s.panning = in.u8() / 4;
                const int relative = in.s8();
                in.skip(1);
                s.name = in.text(22);
                s.c5speed = int(std::clamp(8363 * std::pow(2.0, (relative + fine / 128.0) / 12), 100.0, 10000000.0));
                h.is16 = type & 16;
                h.stereo = type & 32;
                const quint32 unit = quint32((h.is16 ? 2 : 1) * (h.stereo ? 2 : 1));
                const qint64 loopEnd = (qint64(loopStart) + loopLength) / unit;
                if ((type & 3) && loopEnd < 0x7FFFFFFF)
                    s.loop = {(type & 3) == 1 ? LoopMode::Forward : LoopMode::PingPong, int(loopStart / unit), int(loopEnd)};
                static const int waves[4] = {0, 2, 1, 1};
                s.vibWave = waves[b[10] & 3];
                s.vibDepth = std::min(b[12], 64);
                s.vibSpeed = std::min(b[13], 64);
                s.vibRate = b[11] ? std::clamp(s.vibDepth * 256 / b[11], 1, 255) : 0;
                ins->samples.push_back(s);
                headers.push_back(h);
            }
            for (int i = 0; i < count; ++i) {
                const Header &h = headers[size_t(i)];
                Sample &s = ins->samples[size_t(i)];
                const qint64 size2 = std::min<qint64>(h.length, in.size() - in.pos());
                const int unit = (h.is16 ? 2 : 1) * (h.stereo ? 2 : 1);
                const qint64 frames = size2 / unit;
                const qint64 dataStart = in.pos();
                if (frames > 0) {
                    auto d = std::make_shared<SampleData>();
                    d->channels = h.stereo ? 2 : 1;
                    d->pcm.resize(size_t(frames * d->channels));
                    for (int ch = 0; ch < d->channels; ++ch) {
                        int last = 0;
                        for (qint64 k = 0; k < frames; ++k) {
                            last = h.is16 ? int16_t(last + in.s16()) : int8_t(last + in.s8());
                            d->pcm[size_t(k * d->channels + ch)] = int16_t(h.is16 ? last : last * 256);
                        }
                    }
                    s.data = d;
                }
                in.seek(dataStart + size2);
                s.clampLoops();
            }
            if (ins->samples.size() > size_t(kMaxSamplesPerInstrument)) ins->samples.resize(size_t(kMaxSamplesPerInstrument));
            if (ins->name.isEmpty()) ins->name = ins->samples[0].name;
        } else {
            in.seek(start + size);
        }
        if (n < kMaxInstruments) song.instruments.push_back(ins);
    }
    if (instruments > kMaxInstruments) warnings << QString("Only the first %1 instruments were kept.").arg(kMaxInstruments);
    trimOrders(song);
    return song;
}

} // namespace Files
