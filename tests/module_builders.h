// Builds small song files in the old formats, byte by byte, so that the readers
// can be tested without shipping other people's music.
#pragma once

#include <QByteArray>
#include <cmath>
#include <functional>
#include <random>
#include <vector>

namespace Build {

struct Bytes : QByteArray {
    Bytes &u8(int v) { append(char(v)); return *this; }
    Bytes &le16(int v) { return u8(v & 255).u8(v >> 8 & 255); }
    Bytes &be16(int v) { return u8(v >> 8 & 255).u8(v & 255); }
    Bytes &le32(quint32 v) { return le16(int(v & 0xFFFF)).le16(int(v >> 16)); }
    Bytes &text(const char *s, int size, char pad = 0) { append(QByteArray(s).leftJustified(size, pad, true)); return *this; }
    Bytes &fill(int count, int v = 0) { append(QByteArray(count, char(v))); return *this; }
    void put16(int at, int v) { (*this)[at] = char(v & 255); (*this)[at + 1] = char(v >> 8 & 255); }
    void put32(int at, quint32 v) { put16(at, int(v & 0xFFFF)); put16(at + 2, int(v >> 16)); }
    void padTo(int multiple) { while (size() % multiple) u8(0); }
};

// note: semitones, 0 = lowest C of the format's normal range; -1 = none.
struct Note { int note = -1, instr = 0, vol = -1, fx = 0, param = 0; };
using Grid = std::function<Note(int row, int channel)>;

// A plucked, bright test tone: 32 samples per cycle, looped at the end.
inline std::vector<int8_t> tone(int frames = 4096)
{
    std::vector<int8_t> s(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        const double a = i < frames - 1024 ? 1.0 - 0.6 * i / (frames - 1024) : 0.4;
        s[size_t(i)] = int8_t(std::lround(a * (80 * std::sin(i * 2 * M_PI / 32) + 35 * std::sin(i * 2 * M_PI / 16 + 1))));
    }
    return s;
}

// ProTracker, 4 channels. Notes 0..35 are C-1..B-3 of ProTracker.
inline QByteArray mod(const Grid &grid, int patterns = 1)
{
    static const int periods[36] = {856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453, 428, 404, 381, 360, 339, 320,
                                    302, 285, 269, 254, 240, 226, 214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113};
    const auto s = tone();
    Bytes b;
    b.text("test module", 20);
    b.text("tone", 22).be16(int(s.size() / 2)).u8(0).u8(64).be16(int(s.size() - 1024) / 2).be16(512);
    for (int i = 1; i < 31; ++i) b.text("", 22).be16(0).u8(0).u8(0).be16(0).be16(1);
    b.u8(patterns).u8(127);
    for (int i = 0; i < 128; ++i) b.u8(i < patterns ? i : 0);
    b.append("M.K.");
    for (int r = 0; r < 64 * patterns; ++r)
        for (int c = 0; c < 4; ++c) {
            const Note n = grid(r, c);
            const int period = n.note >= 0 ? periods[n.note] : 0;
            b.u8((n.instr & 0xF0) | period >> 8).u8(period & 255).u8((n.instr & 15) << 4 | n.fx).u8(n.param);
        }
    b.append(reinterpret_cast<const char *>(s.data()), int(s.size()));
    return b;
}

// Scream Tracker 3. fx is the effect's letter: 1 = A.
inline QByteArray s3m(const Grid &grid, int channels = 4)
{
    const auto s = tone();
    Bytes b;
    b.text("test module", 28).u8(0x1A).u8(16).le16(0).le16(2).le16(1).le16(1).le16(0).le16(0x1320).le16(2);
    b.append("SCRM");
    b.u8(64).u8(6).u8(125).u8(0x80 | 48).u8(16).u8(252).fill(8).le16(0);
    for (int c = 0; c < 32; ++c) b.u8(c < channels ? (c % 2 ? 8 + c / 2 : c / 2) : 255);
    b.u8(0).u8(255);
    const int pointers = b.size();
    b.le16(0).le16(0);
    for (int c = 0; c < 32; ++c) b.u8(c < channels ? 0x20 | 7 : 0);    // all in the middle
    b.padTo(16);
    b.put16(pointers, b.size() / 16);
    const int ins = b.size();
    b.u8(1).text("tone.smp", 12).u8(0).le16(0).le32(quint32(s.size())).le32(quint32(s.size() - 1024)).le32(quint32(s.size()));
    b.u8(64).u8(0).u8(0).u8(1).le32(8363).fill(12).text("tone", 28).append("SCRS");
    b.padTo(16);
    b.put16(pointers + 2, b.size() / 16);
    Bytes p;
    for (int r = 0; r < 64; ++r) {
        for (int c = 0; c < channels; ++c) {
            const Note n = grid(r, c);
            int what = c;
            if (n.note >= 0 || n.instr) what |= 32;
            if (n.vol >= 0) what |= 64;
            if (n.fx) what |= 128;
            if (what == c) continue;
            p.u8(what);
            if (what & 32) p.u8(n.note >= 0 ? (n.note / 12 + 3) << 4 | n.note % 12 : 255).u8(n.instr);
            if (what & 64) p.u8(n.vol);
            if (what & 128) p.u8(n.fx).u8(n.param);
        }
        p.u8(0);
    }
    b.le16(p.size() + 2).append(p);
    b.padTo(16);
    b.put16(ins + 14, b.size() / 16);
    for (int8_t v : s) b.u8(v + 128);
    return b;
}

// FastTracker 2. vol is the raw volume column byte.
inline QByteArray xm(const Grid &grid, int channels = 4, bool linear = true, bool wide = false)
{
    const auto s = tone();
    Bytes b;
    b.text("Extended Module: ", 17).text("test module", 20, ' ').u8(0x1A).text("test", 20, ' ').le16(0x0104);
    b.le32(276).le16(1).le16(0).le16(channels).le16(1).le16(1).le16(linear ? 1 : 0).le16(6).le16(125).u8(0).fill(255);
    Bytes p;
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < channels; ++c) {
            const Note n = grid(r, c);
            const int note = n.note >= 0 ? n.note + 37 : 0, vol = n.vol >= 0 ? n.vol : 0;
            const int mask = (note ? 1 : 0) | (n.instr ? 2 : 0) | (vol ? 4 : 0) | (n.fx ? 8 : 0) | (n.param ? 16 : 0);
            p.u8(0x80 | mask);
            if (mask & 1) p.u8(note);
            if (mask & 2) p.u8(n.instr);
            if (mask & 4) p.u8(vol);
            if (mask & 8) p.u8(n.fx);
            if (mask & 16) p.u8(n.param);
        }
    b.le32(9).u8(0).le16(64).le16(p.size()).append(p);
    b.le32(263).text("tone", 22).u8(0).le16(1).le32(40).fill(96);
    // Volume envelope: full, waits at the second point, then falls.
    const int env[4][2] = {{0, 64}, {10, 64}, {40, 0}, {41, 0}};
    for (int i = 0; i < 12; ++i) b.le16(i < 4 ? env[i][0] : 0).le16(i < 4 ? env[i][1] : 0);
    b.fill(48).u8(4).u8(0).u8(1).u8(0).u8(0).u8(0).u8(0).u8(0).u8(3).u8(0).fill(4).le16(2048).fill(22);
    const int scale = wide ? 2 : 1;
    b.le32(quint32(s.size()) * scale).le32(quint32(s.size() - 1024) * scale).le32(1024 * scale).u8(64).u8(0).u8(wide ? 0x11 : 1).u8(128).u8(0).u8(0).text("tone", 22);
    int last = 0;
    for (int8_t v : s) {
        const int now = wide ? v * 256 : v;
        if (wide) b.le16(now - last);
        else b.u8(now - last);
        last = now;
    }
    return b;
}

// Impulse Tracker 2.14/2.15 sample compression. Changes the bit width at random
// wherever the values allow it, to exercise every path of the unpacker.
inline QByteArray itCompress(const std::vector<int> &samples, bool is16, bool doubleDelta, unsigned seed)
{
    std::minstd_rand rng(seed);
    const int full = is16 ? 17 : 9;
    const size_t blockLength = is16 ? 0x4000 : 0x8000;
    QByteArray out;
    for (size_t at = 0; at < samples.size(); at += blockLength) {
        Bytes block;
        quint32 bits = 0;
        int have = 0;
        const auto write = [&](int value, int count) {
            for (int i = 0; i < count; ++i) {
                bits |= quint32(value >> i & 1) << have;
                if (++have == 8) { block.u8(int(bits)); bits = 0; have = 0; }
            }
        };
        int width = full, last = 0, lastDelta = 0;
        const auto fits = [&](int v, int w) {
            if (w == full) return true;
            if (v < -(1 << (w - 1)) || v >= 1 << (w - 1)) return false;
            const int code = v & ((1 << w) - 1);
            if (w < 7) return code != 1 << (w - 1);
            const int border = is16 ? (0xFFFF >> (17 - w)) - 8 : (0xFF >> (9 - w)) - 4;
            return !(code > border && code <= border + (is16 ? 16 : 8));
        };
        for (size_t i = at; i < std::min(samples.size(), at + blockLength); ++i) {
            const auto wrap = [is16](int v) { return is16 ? int(int16_t(v)) : int(int8_t(v)); };
            int d = wrap(samples[i] - last);
            last = samples[i];
            if (doubleDelta) { const int dd = wrap(d - lastDelta); lastDelta = d; d = dd; }
            int want = width;
            if (!fits(d, width) || rng() % 20 == 0) {
                do want = 1 + int(rng() % unsigned(full)); while (!fits(d, want));
            }
            if (want != width) {
                if (width == full) write((1 << (full - 1)) | (want - 1), full);
                else if (width < 7) { write(1 << (width - 1), width); write(want < width ? want - 1 : want - 2, is16 ? 4 : 3); }
                else write((is16 ? (0xFFFF >> (17 - width)) - 8 : (0xFF >> (9 - width)) - 4) + (want < width ? want : want - 1), width);
                width = want;
            }
            write(width == full ? d & (is16 ? 0xFFFF : 0xFF) : d & ((1 << width) - 1), width);
        }
        if (have) block.u8(int(bits));
        Bytes length;
        length.le16(block.size());
        out += length + block;
    }
    return out;
}

// Replaces the data of the first sample of an .it file by a compressed copy.
inline QByteArray withCompressedSample(const QByteArray &it, const std::vector<int> &samples, bool is16, bool doubleDelta, unsigned seed)
{
    Bytes b;
    b.append(it);
    const int at = b.indexOf("IMPS");
    b[at + 0x12] = char(1 | (is16 ? 2 : 0) | 8);
    b[at + 0x2E] = char(1 | (doubleDelta ? 4 : 0));
    b.put32(at + 0x30, quint32(samples.size()));
    b.put32(at + 0x48, quint32(b.size()));
    b.append(itCompress(samples, is16, doubleDelta, seed));
    return b;
}
}
