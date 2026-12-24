// Reading and writing song and sound files.
//
//   .lavender  Lavender Tracker's own format; keeps everything
//   .it        Impulse Tracker; read and write (Schism Tracker, OpenMPT)
//   .xm .s3m .mod   other classic tracker formats; read only
//   .wav       sounds in, finished songs out
//
// All functions report problems by returning a non-empty, human readable error.
#pragma once

#include "../core/song.h"

#include <QByteArray>
#include <QString>
#include <functional>

struct LoadResult {
    std::shared_ptr<Song> song;                // null if loading failed
    QString error;                             // why it failed
    QStringList warnings;                      // things that could not be kept
    QString format;                            // "Impulse Tracker (.it)"
};

namespace Files {
extern const char *const kSongExtension;       // "lavender"

// Looks at the contents, not the name, to decide what kind of file it is.
LoadResult loadSong(const QString &path);
LoadResult loadSong(const QByteArray &bytes);

QByteArray toLavender(const Song &song);
QByteArray toImpulseTracker(const Song &song, QStringList *warnings);
// Writes to a temporary file first, so a failure never ruins an existing song.
QString writeFile(const QString &path, const QByteArray &bytes);

// The individual readers. They throw QString on bad data.
Song readLavender(const QByteArray &bytes);
Song readImpulseTracker(const QByteArray &bytes, QStringList &warnings);
Song readFastTracker(const QByteArray &bytes, QStringList &warnings);
Song readScreamTracker(const QByteArray &bytes, QStringList &warnings);
Song readProTracker(const QByteArray &bytes, QStringList &warnings);

// --- sounds ---
// WAV is read directly; other formats (MP3, FLAC, OGG...) through ffmpeg, if
// it is installed.
QString loadSample(const QString &path, Sample &out);
QString readWav(const QByteArray &bytes, Sample &out);
QByteArray sampleToWav(const Sample &sample);
QString soundFileFilter();                     // for file dialogs

// --- export ---
struct ExportOptions {
    int sampleRate = 48000;
    int bits = 24;                             // 16 or 24, or 32 for float
    double fadeOutSeconds = 0;                 // for songs that loop for ever
    double maxTailSeconds = 8;                 // let the last notes ring out
    bool normalize = false;
};
// progress gets 0..1 and returns false to cancel.
QString exportWav(const SongPtr &song, const QString &path, const ExportOptions &options,
                  const std::function<bool(double)> &progress);

// Stems: the song taken apart into several files, for mixing it elsewhere.
enum class StemsBy { Channel, Instrument };
struct StemPart {
    int number = 0;                            // of the channel or instrument, from 1
    QString name;                              // may be empty
    int notes = 0;
    bool muted = false;
};
struct Stem {
    QString name;                              // of the file, without .wav
    std::vector<int> numbers;                  // the parts that go into it
};
// The channels or instruments that play any notes.
std::vector<StemPart> stemParts(const Song &song, StemsBy by);
// All files get the same length and are made louder or quieter by the same
// amount, so that together they are the song again, just loud enough not to
// distort. `written` gets the files; parts that stay silent have none. Files
// of the same name are replaced, but only once everything has gone well.
QString exportStems(const SongPtr &song, const QString &folder, StemsBy by, const std::vector<Stem> &stems, const ExportOptions &options,
                    const std::function<bool(double)> &progress, QStringList *written = nullptr);
// Without the characters that Windows, Linux or macOS do not allow in names.
QString safeFileName(const QString &name);
}

// Little-endian reader that refuses to run past the end of the data.
class ByteReader {
public:
    explicit ByteReader(const QByteArray &b) : m_data(b) {}
    int size() const { return m_data.size(); }
    int pos() const { return m_pos; }
    bool atEnd() const { return m_pos >= m_data.size(); }
    void seek(qint64 p) { need(p, 0); m_pos = int(p); }
    void skip(qint64 n) { seek(m_pos + n); }
    int u8() { need(m_pos, 1); return uint8_t(m_data[m_pos++]); }
    int s8() { return int8_t(u8()); }
    int u16() { const int a = u8(); return a | u8() << 8; }
    int s16() { return int16_t(u16()); }
    quint32 u32() { const quint32 a = quint32(u16()); return a | quint32(u16()) << 16; }
    int u16be() { const int a = u8(); return a << 8 | u8(); }
    QByteArray bytes(qint64 n) { need(m_pos, n); const QByteArray r = m_data.mid(m_pos, int(n)); m_pos += int(n); return r; }
    // A fixed-size text field, padded with zeros or spaces.
    QString text(int n);

private:
    void need(qint64 at, qint64 n) const {
        if (at < 0 || n < 0 || at + n > m_data.size()) throw QString("The file is damaged or incomplete.");
    }
    QByteArray m_data;
    int m_pos = 0;
};
