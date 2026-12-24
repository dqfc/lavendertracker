// Sound files: reading samples and exporting finished songs.
#include "../engine/player.h"
#include "files.h"

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>

namespace Files {

// ============================================================== reading ===

QString readWav(const QByteArray &bytes, Sample &out)
{
    if (!bytes.startsWith("RIFF") || bytes.mid(8, 4) != "WAVE") return "This is not a WAV file.";
    try {
        ByteReader in(bytes);
        in.seek(12);
        int format = 0, channels = 0, rate = 0, bits = 0, rootNote = -1;
        QByteArray data;
        Loop loop;
        while (in.pos() + 8 <= in.size()) {
            const QByteArray id = in.bytes(4);
            // Programs that stream WAV files write a dummy size; trust the file.
            // (Read it first: the position must be the one after the size.)
            const qint64 stated = in.u32();
            const qint64 size = std::min<qint64>(stated, in.size() - in.pos());
            const qint64 next = std::min<qint64>(in.pos() + size + (size & 1), in.size());
            if (id == "fmt " && size >= 16) {
                format = in.u16();
                channels = in.u16();
                rate = int(in.u32());
                in.skip(6);
                bits = in.u16();
                if (format == 0xFFFE && size >= 26) { in.skip(8); format = in.u16(); }
            } else if (id == "data") {
                data = in.bytes(size);
            } else if (id == "smpl" && size >= 36) {
                in.skip(12);
                rootNote = int(in.u32());
                in.skip(12);
                const quint32 loops = in.u32();
                in.skip(4);
                if (loops > 0 && size >= 60) {
                    in.skip(4);
                    const quint32 type = in.u32(), start = in.u32(), end = in.u32();
                    if (end < 0x7FFFFFFF && start < end)
                        loop = {type == 1 ? LoopMode::PingPong : LoopMode::Forward, int(start), int(end) + 1};
                }
            }
            in.seek(next);
        }
        const bool isFloat = format == 3;
        if ((format != 1 && !isFloat) || channels < 1 || rate < 1 ||
            !(isFloat ? bits == 32 || bits == 64 : bits == 8 || bits == 16 || bits == 24 || bits == 32))
            return "This kind of WAV file is not supported (it may be compressed).";
        const int width = bits / 8;
        const int frames = data.size() / (width * channels);
        if (frames < 1) return "The file contains no sound.";
        auto d = std::make_shared<SampleData>();
        d->channels = std::min(channels, 2);   // of surround files keep the front pair
        d->pcm.resize(size_t(frames) * size_t(d->channels));
        const auto read = [&](const char *p) -> double {
            switch (bits) {
            case 8: return (uint8_t(*p) - 128) / 128.0;
            case 16: return qFromLittleEndian<qint16>(p) / 32768.0;
            case 24: return ((uint8_t(p[0]) | uint8_t(p[1]) << 8 | int8_t(p[2]) * 65536)) / 8388608.0;
            case 32:
                if (isFloat) return double(qFromLittleEndian<float>(p));
                return qFromLittleEndian<qint32>(p) / 2147483648.0;
            default: return qFromLittleEndian<double>(p);
            }
        };
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < d->channels; ++c) {
                const double v = read(data.constData() + (qint64(i) * channels + c) * width);
                d->pcm[size_t(i) * size_t(d->channels) + size_t(c)] = int16_t(std::lround(std::clamp(std::isfinite(v) ? v : 0.0, -1.0, 32767 / 32768.0) * 32768));
            }
        out.data = d;
        // MIDI note 60 is middle C, which is C-5 here.
        const double tune = rootNote > 0 && rootNote < 128 ? std::pow(2.0, (60 - rootNote) / 12.0) : 1;
        out.c5speed = int(std::clamp(rate * tune, 100.0, 10000000.0));
        out.loop = loop.active() ? loop : Loop{LoopMode::Off, 0, frames};
        out.sustain = {LoopMode::Off, 0, frames};
        out.clampLoops();
        return {};
    } catch (const QString &e) {
        return e;
    }
}

QString soundFileFilter()
{
    return "Sounds (*.wav *.flac *.ogg *.mp3 *.aif *.aiff *.opus *.m4a);;All files (*)";
}

QString loadSample(const QString &path, Sample &out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString("Could not open \"%1\": %2.").arg(path, f.errorString());
    QByteArray bytes = f.readAll();
    QString error = readWav(bytes, out);
    if (!error.isEmpty()) {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        if (ffmpeg.isEmpty())
            return bytes.startsWith("RIFF") ? error
                : QString("Only WAV files can be read directly. To load MP3, FLAC, OGG and other formats, install the free program \"ffmpeg\", or convert the file to WAV first.");
        QProcess p;
        p.start(ffmpeg, {"-v", "error", "-nostdin", "-i", QFileInfo(path).absoluteFilePath(), "-vn", "-f", "wav", "-c:a", "pcm_s16le", "-"});
        if (!p.waitForFinished(60000) || p.exitCode() != 0) {
            p.kill();
            p.waitForFinished(1000);
            return "This file could not be read as a sound.";
        }
        error = readWav(p.readAllStandardOutput(), out);
        if (!error.isEmpty()) return error;
    }
    out.name = QFileInfo(path).completeBaseName();
    return {};
}

// ============================================================== writing ===

static void put32(QByteArray &b, quint32 v) { v = qToLittleEndian(v); b.append(reinterpret_cast<const char *>(&v), 4); }
static void put16(QByteArray &b, int v) { b.append(char(v & 255)); b.append(char(v >> 8 & 255)); }

static QByteArray wavHeader(int rate, int channels, int bits, quint32 dataBytes, quint32 extraBytes = 0)
{
    QByteArray h;
    h.append("RIFF");
    put32(h, 36 + dataBytes + extraBytes);
    h.append("WAVEfmt ");
    put32(h, 16);
    put16(h, bits == 32 ? 3 : 1);
    put16(h, channels);
    put32(h, quint32(rate));
    put32(h, quint32(rate * channels * bits / 8));
    put16(h, channels * bits / 8);
    put16(h, bits);
    h.append("data");
    put32(h, dataBytes);
    return h;
}

QByteArray sampleToWav(const Sample &s)
{
    if (s.isEmpty()) return {};
    const quint32 bytes = quint32(s.data->pcm.size() * 2);
    QByteArray smpl;
    if (s.loop.active()) {
        smpl.append("smpl");
        put32(smpl, 60);
        for (quint32 v : {0u, 0u, 1000000000u / quint32(s.c5speed), 60u, 0u, 0u, 0u, 1u, 0u,
                          0u, s.loop.mode == LoopMode::PingPong ? 1u : 0u, quint32(s.loop.start), quint32(s.loop.end - 1), 0u, 0u})
            put32(smpl, v);
    }
    QByteArray b = wavHeader(s.c5speed, s.data->channels, 16, bytes, quint32(smpl.size()));
    for (int16_t v : s.data->pcm) put16(b, uint16_t(v));
    return b + smpl;
}

namespace {

// Runs a private player over the song and hands out blocks of sound: the whole
// song in one buffer or, with partOf, taken apart into several.
class SongRenderer {
public:
    SongRenderer(const SongPtr &song, const ExportOptions &o, Player::PartOf partOf = {}) : m_o(o), m_player(o.sampleRate), m_partOf(std::move(partOf))
    {
        const Player::Length len = Player::measure(song);
        m_total = qint64(len.seconds * o.sampleRate);
        m_fade = len.loops ? qint64(o.fadeOutSeconds * o.sampleRate) : 0;
        m_player.setSong(song);
        m_player.setRepeatSong(m_fade > 0);
        m_player.setStopWhenLooping(m_fade == 0);
        m_player.playSong();
    }

    // Returns the number of frames written to the buffers, 0 at the end.
    int next(const std::vector<float *> &out, int frames)
    {
        if (m_fade > 0) {
            const qint64 end = m_total + m_fade;
            const int n = int(std::min<qint64>(frames, end - m_done));
            if (n <= 0) return 0;
            render(out, n);
            fade(out, n, [&](int i) { return double(end - m_done - i) / double(m_fade); });
            m_done += n;
            return n;
        }
        if (!m_player.isPlaying()) {
            if (!m_player.hasActiveVoices() || m_tail >= qint64(m_o.maxTailSeconds * m_o.sampleRate)) return 0;
            if (m_tail == 0) m_player.releaseAll();
            m_tail += frames;
        }
        render(out, frames);
        m_done += frames;
        // Fade the ringing notes at the very end rather than cutting them off.
        const qint64 limit = qint64(m_o.maxTailSeconds * m_o.sampleRate);
        if (m_tail > 0 && limit > 0) fade(out, frames, [&](int i) { return 2.0 * double(limit - m_tail + frames - i) / double(limit); });
        return frames;
    }

    double progress() const { return std::min(1.0, double(m_done) / double(std::max<qint64>(1, m_total + m_fade))); }

private:
    void render(const std::vector<float *> &out, int frames)
    {
        if (m_partOf) m_player.renderParts(out, frames, m_partOf);
        else m_player.render(out[0], frames);
    }
    template <class Gain> static void fade(const std::vector<float *> &out, int frames, Gain gain)
    {
        for (int i = 0; i < frames; ++i) {
            const float g = float(std::clamp(gain(i), 0.0, 1.0));
            for (float *p : out) { p[2 * i] *= g; p[2 * i + 1] *= g; }
        }
    }

    ExportOptions m_o;
    Player m_player;
    Player::PartOf m_partOf;
    qint64 m_total = 0, m_fade = 0, m_done = 0, m_tail = 0;
};

constexpr int kBlock = 2048;
constexpr float kLoudest = 0.98f;              // leaves a little room below the limit

float peakOf(const std::vector<float> &buf, int frames)
{
    float peak = 0;
    for (int i = 0; i < frames * 2; ++i) peak = std::max(peak, std::abs(buf[size_t(i)]));
    return peak;
}

// A WAV file that is being written. The one it replaces stays until finish().
class WavWriter {
public:
    WavWriter(const QString &path, const ExportOptions &o) : m_file(path), m_o(o)
    {
        if (m_file.open(QIODevice::WriteOnly)) m_file.write(wavHeader(o.sampleRate, 2, o.bits, 0));
    }

    void add(const std::vector<float> &buf, int frames, float gain)
    {
        m_block.clear();
        for (int i = 0; i < frames * 2; ++i) {
            const float v = std::clamp(buf[size_t(i)] * gain, -1.0f, 1.0f);
            if (m_o.bits == 32) {
                quint32 raw;
                std::memcpy(&raw, &v, 4);
                put32(m_block, raw);
            } else if (m_o.bits == 24) {
                const int x = int(std::lround(double(v) * 8388607));
                put16(m_block, x & 0xFFFF);
                m_block.append(char(x >> 16 & 255));
            } else {
                put16(m_block, int(std::lround(double(v) * 32767)));
            }
        }
        m_file.write(m_block);
        m_bytes += quint32(m_block.size());
    }

    // Empty while all is well.
    QString error() const { return m_file.error() == QFileDevice::NoError ? QString() : QString("Could not write \"%1\": %2.").arg(m_file.fileName(), m_file.errorString()); }

    QString finish()
    {
        if (m_file.seek(0)) m_file.write(wavHeader(m_o.sampleRate, 2, m_o.bits, m_bytes));
        m_file.commit();
        return error();
    }

private:
    QSaveFile m_file;
    ExportOptions m_o;
    QByteArray m_block;
    quint32 m_bytes = 0;
};

} // namespace

QString exportWav(const SongPtr &song, const QString &path, const ExportOptions &o, const std::function<bool(double)> &progress)
{
    std::vector<float> buf(kBlock * 2);
    float gain = 1;
    const int passes = o.normalize ? 2 : 1;
    if (o.normalize) {
        float peak = 0;
        SongRenderer r(song, o);
        while (const int n = r.next({buf.data()}, kBlock)) {
            peak = std::max(peak, peakOf(buf, n));
            if (!progress(r.progress() / passes)) return "Cancelled.";
        }
        if (peak > 0) gain = kLoudest / peak;
    }
    WavWriter file(path, o);
    SongRenderer r(song, o);
    while (const int n = file.error().isEmpty() ? r.next({buf.data()}, kBlock) : 0) {
        file.add(buf, n, gain);
        if (!progress((passes - 1 + r.progress()) / passes)) return "Cancelled.";
    }
    return file.error().isEmpty() ? file.finish() : file.error();
}

QString safeFileName(const QString &name)
{
    QString s = name;
    s.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1f]+"), " ");
    s = s.simplified().left(100);
    while (s.endsWith('.') || s.endsWith(' ')) s.chop(1);
    while (s.startsWith('.')) s.remove(0, 1);  // such files are hidden
    return s;
}

// ================================================================ stems ===

std::vector<StemPart> stemParts(const Song &song, StemsBy by)
{
    std::map<int, StemPart> parts;
    std::map<int, std::map<int, int>> played;  // channel: instrument: notes
    std::vector<int> current(size_t(song.numChannels()), 0);
    for (int order : song.orders) {
        const Pattern *p = song.pattern(order);
        for (int r = 0; p && r < p->rows(); ++r)
            for (int ch = 0; ch < song.numChannels(); ++ch) {
                const Cell &cell = p->at(r, ch);
                int &instr = current[size_t(ch)];
                if (cell.instr) instr = cell.instr;
                if (!isRealNote(cell.note) || !song.instrument(instr)) continue;
                const bool muted = song.channels[size_t(ch)].muted;
                if (by == StemsBy::Instrument && muted) continue;
                StemPart &part = parts[by == StemsBy::Channel ? ch + 1 : instr];
                ++part.notes;
                part.muted = muted;
                ++played[ch + 1][instr];
            }
    }
    std::vector<StemPart> list;
    for (auto &[number, part] : parts) {
        part.number = number;
        int instr = number;
        if (by == StemsBy::Channel) {
            part.name = song.channels[size_t(number - 1)].name.simplified();
            // A channel without a name is called after the sound it plays most.
            const auto &uses = played[number];
            instr = std::max_element(uses.begin(), uses.end(), [](const auto &a, const auto &b) { return a.second < b.second; })->first;
        }
        if (part.name.isEmpty()) part.name = song.instrument(instr)->name.simplified();
        list.push_back(part);
    }
    return list;
}

QString exportStems(const SongPtr &song, const QString &folder, StemsBy by, const std::vector<Stem> &stems, const ExportOptions &o,
                    const std::function<bool(double)> &progress, QStringList *written)
{
    // One more buffer than there are files, for all that goes into none of them.
    const int rest = int(stems.size());
    std::map<int, int> stemOf;
    auto copy = std::make_shared<Song>(*song);
    for (int i = 0; i < rest; ++i)
        for (int number : stems[size_t(i)].numbers) {
            stemOf[number] = i;
            // Asking for a muted channel means wanting to hear it.
            if (by == StemsBy::Channel && number <= copy->numChannels()) copy->channels[size_t(number - 1)].muted = false;
        }
    const auto partOf = [&](int channel, int instr) {
        const auto it = stemOf.find(by == StemsBy::Channel ? channel + 1 : instr);
        return it == stemOf.end() ? rest : it->second;
    };
    std::vector<std::vector<float>> bufs(size_t(rest) + 1, std::vector<float>(kBlock * 2));
    std::vector<float *> out;
    for (auto &b : bufs) out.push_back(b.data());

    // First listen for the loudest moment of the whole and of every part.
    std::vector<float> peaks(size_t(rest), 0.0f), whole(kBlock * 2);
    float loudest = 0;
    SongRenderer listen(copy, o, partOf);
    while (const int n = listen.next(out, kBlock)) {
        std::fill(whole.begin(), whole.end(), 0.0f);
        for (const auto &b : bufs)
            for (size_t i = 0; i < size_t(n) * 2; ++i) whole[i] += b[i];
        loudest = std::max(loudest, peakOf(whole, n));
        for (size_t i = 0; i < peaks.size(); ++i) { peaks[i] = std::max(peaks[i], peakOf(bufs[i], n)); loudest = std::max(loudest, peaks[i]); }
        if (!progress(listen.progress() / 2)) return "Cancelled.";
    }

    std::vector<std::unique_ptr<WavWriter>> files(stems.size());
    QStringList paths;
    for (size_t i = 0; i < stems.size(); ++i) {
        if (peaks[i] <= 0) continue;
        paths << folder + "/" + stems[i].name + ".wav";
        files[i] = std::make_unique<WavWriter>(paths.last(), o);
        if (!files[i]->error().isEmpty()) return files[i]->error();
    }
    if (paths.isEmpty()) return "There is nothing to hear in the chosen parts.";
    SongRenderer r(copy, o, partOf);
    while (const int n = r.next(out, kBlock)) {
        for (size_t i = 0; i < files.size(); ++i) {
            if (!files[i]) continue;
            files[i]->add(bufs[i], n, kLoudest / loudest);
            if (!files[i]->error().isEmpty()) return files[i]->error();
        }
        if (!progress((1 + r.progress()) / 2)) return "Cancelled.";
    }
    for (auto &f : files) {
        const QString error = f ? f->finish() : QString();
        if (!error.isEmpty()) return error;
    }
    if (written) *written = paths;
    return {};
}

} // namespace Files
