// Tests of everything without a window: the song, the player and the files.
#include "core/demo_song.h"
#include "io/demo_songs.h"
#include "core/effects.h"
#include "core/sample_ops.h"
#include "core/starter_sounds.h"
#include "engine/player.h"
#include "io/files.h"
#include "module_builders.h"

#include <QTemporaryDir>
#include <QtTest>
#include <cstring>

static std::vector<float> play(Player &p, double seconds)
{
    std::vector<float> out(size_t(seconds * p.sampleRate()) * 2);
    for (size_t at = 0; at < out.size(); at += 1024) p.render(out.data() + at, int(std::min<size_t>(512, (out.size() - at) / 2)));
    return out;
}

static double loudness(const std::vector<float> &v, double from = 0, double to = 1e9, int rate = 48000)
{
    double sum = 0;
    size_t n = 0;
    for (size_t i = size_t(from * rate) * 2; i < v.size() && double(i) < to * rate * 2; ++i, ++n) sum += double(v[i]) * v[i];
    return n ? std::sqrt(sum / double(n)) : 0;
}

// Pitch of the left channel, from upward zero crossings.
static double pitch(const std::vector<float> &v, double from, double to, int rate = 48000)
{
    int count = 0;
    double first = -1, last = 0;
    for (size_t i = size_t(from * rate); i + 1 < size_t(to * rate); ++i) {
        const float a = v[2 * i], b = v[2 * i + 2];
        if (a < 0 && b >= 0) { last = double(i) + double(a / (a - b)); if (first < 0) first = last; else ++count; }
    }
    return count ? count * rate / (last - first) : 0;
}

static Instrument sineInstrument()
{
    std::vector<double> wave(100);
    for (size_t i = 0; i < wave.size(); ++i) wave[i] = 0.8 * std::sin(double(i) * 2 * M_PI / 100);
    Instrument ins;
    ins.name = "sine";
    Sample s;
    s.data = SampleOps::fromFloats(wave);
    s.c5speed = 44000;                          // 440 Hz at C-5
    s.loop = {LoopMode::Forward, 0, 100};
    ins.samples.push_back(s);
    return ins;
}

static Song sineSong(int channels = 1, int rows = 16)
{
    Song s = Song::makeEmpty(channels, rows);
    s.addInstrument(sineInstrument());
    return s;
}

static QByteArray bytesOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// The contents of a WAV file with 32 bit float samples, as the exporter writes it.
static std::vector<float> floats(const QString &path)
{
    const QByteArray b = bytesOf(path).mid(44);
    std::vector<float> v(size_t(b.size()) / 4);
    std::memcpy(v.data(), b.constData(), v.size() * 4);
    return v;
}

static QString difference(const Song &a, const Song &b, bool native)
{
    if (a.title != b.title) return "title";
    if (a.message != b.message) return "message";
    if (a.orders != b.orders) return "orders";
    if (a.patterns.size() != b.patterns.size()) return "number of patterns";
    if (a.instruments.size() != b.instruments.size()) return "number of instruments";
    if (a.numChannels() != b.numChannels()) return QString("channels %1 %2").arg(a.numChannels()).arg(b.numChannels());
    if (a.speed != b.speed || a.tempo != b.tempo || a.globalVolume != b.globalVolume || a.mixVolume != b.mixVolume || a.separation != b.separation) return "settings";
    if (a.rowsPerBar != b.rowsPerBar || a.rowsPerBeat != b.rowsPerBeat) return "rows per beat";
    for (int c = 0; c < a.numChannels(); ++c) {
        const ChannelInfo &x = a.channels[size_t(c)], &y = b.channels[size_t(c)];
        if (x.name != y.name || x.volume != y.volume || x.panning != y.panning || x.surround != y.surround) return QString("channel %1").arg(c);
    }
    for (size_t i = 0; i < a.patterns.size(); ++i) {
        const Pattern &x = *a.patterns[i], &y = *b.patterns[i];
        if (x.name != y.name || x.rows() != y.rows() || x.channels() != y.channels()) return QString("pattern %1").arg(i);
        for (int r = 0; r < x.rows(); ++r) for (int c = 0; c < x.channels(); ++c)
            if (x.at(r, c) != y.at(r, c)) return QString("pattern %1 row %2 channel %3").arg(i).arg(r).arg(c);
    }
    for (size_t i = 0; i < a.instruments.size(); ++i) {
        const Instrument &x = *a.instruments[i], &y = *b.instruments[i];
        const QString where = QString("instrument %1: ").arg(i + 1);
        if (x.name != y.name || x.nna != y.nna || x.fadeOut != y.fadeOut || x.dupCheck != y.dupCheck || x.dupAction != y.dupAction) return where + "basics";
        if (x.globalVolume != y.globalVolume || x.panning != y.panning || x.randomVolume != y.randomVolume || x.randomPanning != y.randomPanning || x.cutoff != y.cutoff || x.resonance != y.resonance) return where + "levels";
        if (x.pitchEnvIsFilter != y.pitchEnvIsFilter) return where + "filter envelope";
        for (auto e : {&Instrument::volEnv, &Instrument::panEnv, &Instrument::pitchEnv}) {
            const Envelope &p = x.*e, &q = y.*e;
            if (p.enabled != q.enabled) return where + "envelope on/off";
            if (!p.enabled) continue;          // an unused one may be stored differently
            if (p.loop != q.loop || p.sustain != q.sustain || p.points.size() != q.points.size()) return where + "envelope";
            for (size_t k = 0; k < p.points.size(); ++k) if (p.points[k].tick != q.points[k].tick || p.points[k].value != q.points[k].value) return where + "envelope point";
        }
        if (native && x.samples.size() != y.samples.size()) return where + "samples";
        for (int n = 0; n < kNumNotes; ++n) {
            const KeyMapEntry p = x.keymap[size_t(n)], q = y.keymap[size_t(n)];
            if (p.sample >= x.samples.size()) continue;
            if (q.sample >= y.samples.size()) return where + "lost sample";
            const Sample &s = x.samples[p.sample], &t = y.samples[q.sample];
            if (p.note != q.note || s.name != t.name || s.c5speed != t.c5speed || s.volume != t.volume || s.globalVolume != t.globalVolume || s.panning != t.panning) return where + "sample settings of key " + QString::number(n);
            if (s.loop.mode != t.loop.mode || (s.loop.active() && (s.loop.start != t.loop.start || s.loop.end != t.loop.end)) || s.sustain.mode != t.sustain.mode) return where + "loops";
            if (s.vibDepth != t.vibDepth || s.vibSpeed != t.vibSpeed || s.vibRate != t.vibRate || s.vibWave != t.vibWave) return where + "vibrato";
            if (s.data != t.data && (s.data->channels != t.data->channels || s.data->pcm != t.data->pcm)) return where + "sound of key " + QString::number(n);
        }
    }
    return {};
}

class TestCore : public QObject {
    Q_OBJECT
private slots:
    void noteNames()
    {
        QCOMPARE(noteName(kNoteMiddleC), QString("C-5"));
        for (int n = 1; n <= 120; ++n) QCOMPARE(noteFromName(noteName(n)), n);
    }

    void effectsAreExplained()
    {
        // Every possible effect says something sensible.
        for (char letter = 'A'; letter <= 'Z'; ++letter)
            for (int p = 0; p < 256; ++p) {
                const QString text = describeEffect(letter, p, 6);
                QVERIFY2(text.size() > 5, qPrintable(effectCode(letter, p)));
                QVERIFY2(text.endsWith('.') || text.endsWith('!'), qPrintable(effectCode(letter, p) + ": " + text));
            }
        for (const EffectInfo &e : effectCatalogue()) {
            QVERIFY(!e.summary.isEmpty() && !e.details.isEmpty() && !e.tip.isEmpty());
            QCOMPARE(findEffect(e.letter, e.defaultParam())->id, e.id);
        }
    }

    // --- playing ---
    void pitchIsRight()
    {
        auto s = std::make_shared<Song>(sineSong());
        Pattern &p = s->editPattern(0);
        p.at(0, 0).note = kNoteMiddleC;
        p.at(0, 0).instr = 1;
        p.at(8, 0).note = kNoteMiddleC + 12;
        p.at(8, 0).instr = 1;
        Player player;
        player.setSong(s);
        player.playSong();
        const auto out = play(player, 1.9);
        QVERIFY2(std::abs(pitch(out, 0.1, 0.9) - 440) < 0.5, qPrintable(QString::number(pitch(out, 0.1, 0.9))));
        QVERIFY(std::abs(pitch(out, 1.05, 1.85) - 880) < 1);
    }

    void noteOffAndCut()
    {
        for (int stop : {int(kNoteOff), int(kNoteCut)}) {
            auto s = std::make_shared<Song>(sineSong());
            Pattern &p = s->editPattern(0);
            p.at(0, 0).note = kNoteMiddleC;
            p.at(0, 0).instr = 1;
            p.at(4, 0).note = uint8_t(stop);
            // A note off needs something to end the note: an envelope.
            Envelope &e = s->editInstrument(1).volEnv;
            e.enabled = e.sustain = true;
            e.points = {{0, 64}, {5, 0}};
            Player player;
            player.setSong(s);
            player.playSong();
            const auto out = play(player, 1.5);
            QVERIFY(loudness(out, 0.1, 0.4) > 0.05);
            QVERIFY(loudness(out, 0.9, 1.4) < 1e-4);
        }
    }

    void lengthsAndJumps()
    {
        Song s = sineSong(1, 64);
        const auto seconds = [&] { return Player::measure(std::make_shared<Song>(s)).seconds; };
        QVERIFY(std::abs(seconds() - 7.68) < 1e-6);
        s.speed = 3;
        QVERIFY(std::abs(seconds() - 3.84) < 1e-6);
        s.speed = 6;
        s.editPattern(0).at(31, 0).setEffect('C', 0);
        QVERIFY(std::abs(seconds() - 3.84) < 1e-6);
        s.editPattern(0).at(31, 0).setEffect('S', 0xB3);       // the last 1 row 3 more times
        s.editPattern(0).at(63, 0).setEffect('B', 0);
        s.editPattern(0).at(28, 0).setEffect('S', 0xB0);
        const auto len = Player::measure(std::make_shared<Song>(s));
        QVERIFY2(std::abs(len.seconds - 0.12 * (64 + 3 * 4)) < 1e-6, qPrintable(QString::number(len.seconds)));
        QVERIFY(len.loops);
    }

    void demoSongPlaysCleanly()
    {
        auto s = std::make_shared<Song>(makeDemoSong());
        const auto len = Player::measure(s);
        QVERIFY(len.seconds > 60 && len.seconds < 90 && !len.loops);
        Player player;
        player.setSong(s);
        player.playSong();
        const auto out = play(player, len.seconds + 3);
        for (float v : out) QVERIFY(std::isfinite(v) && std::abs(v) <= 1.0f);
        for (double t = 0; t + 4 < len.seconds; t += 4) QVERIFY2(loudness(out, t, t + 4) > 0.01, qPrintable(QString("silent at %1 s").arg(t)));
        QVERIFY(!player.isPlaying());
    }

    void demoSongsPlayCleanly()
    {
        QCOMPARE(int(demoSongs().size()), 18);
        QCOMPARE(int(demoSongs()[0].rights), int(DemoSong::Ours));
        for (const DemoSong &info : demoSongs()) {
            const auto s = std::make_shared<Song>(loadDemoSong(info));
            QCOMPARE(s->title, QString(info.title));
            QVERIFY(info.rights == DemoSong::Ours || (s->message.startsWith(info.credit()) && s->message.contains(info.terms())));
            QCOMPARE(s->numChannels(), info.channels);
            const auto len = Player::measure(s);
            QVERIFY2(std::abs(len.seconds - info.seconds) < 1, qPrintable(QString("%1: %2 s").arg(info.file).arg(len.seconds)));
            Player player;
            player.setSong(s);
            player.playSong();
            const auto out = play(player, 20);
            for (float v : out) QVERIFY(std::isfinite(v) && std::abs(v) <= 1.0f);
            for (double t = 0; t < 20; t += 4) QVERIFY2(loudness(out, t, t + 4) > 0.01, qPrintable(QString("%1 is silent at %2 s").arg(info.file).arg(t)));
            // What we show is the name from the list, everywhere.
            for (const auto &i : s->instruments) QVERIFY(!i->name.contains("porncop"));
            // It survives being saved as one's own.
            QCOMPARE(Files::loadSong(Files::toLavender(*s)).song->patterns.size(), s->patterns.size());
        }
    }

    void starterSoundsAreHeard()
    {
        for (const StarterSound &info : starterSounds()) {
            Song s = Song::makeEmpty(1, 64);
            s.addInstrument(makeStarterSound(info.id));
            Player player;
            player.setSong(std::make_shared<Song>(s));
            player.previewOn(1, 1, info.previewNote);
            auto out = play(player, 3);
            QVERIFY2(loudness(out, 0, info.id == "riser" ? 3 : 0.5) > 0.004, qPrintable(info.id));
            player.previewOff(1);
            play(player, 12);
            QVERIFY2(loudness(play(player, 0.5)) < 1e-3, qPrintable(info.id + " never stops"));
        }
    }

    void recordedSoundsAreInTune()
    {
        int checked = 0;
        for (const StarterSound &info : starterSounds()) {
            if (info.category != "Real instruments") continue;
            const Instrument ins = info.make();
            QVERIFY(ins.samples.size() >= 3);
            for (int n = 1; n <= kNumNotes; ++n) {
                const KeyMapEntry &k = ins.keymap[size_t(n - 1)];
                QVERIFY2(k.note == n && k.sample < ins.samples.size(), qPrintable(info.id));
                if (n > 1) QVERIFY(k.sample >= ins.keymap[size_t(n - 2)].sample);   // higher keys, higher recordings
            }
            for (const Sample &s : ins.samples) {
                if (!s.loop.active()) continue;            // struck and plucked tones confuse the measurement
                const double hz = SampleOps::detectPitch(*s.data, s.c5speed);
                QVERIFY2(hz > 0, qPrintable(s.name));
                const double octaves = std::log2(hz / 261.6256);
                QVERIFY2(std::abs(octaves - std::round(octaves)) * 1200 < 25, qPrintable(QString("%1: %2 Hz").arg(s.name).arg(hz)));
                ++checked;
            }
        }
        QVERIFY(checked > 25);
    }

    void recordedNotesHoldSteadily()
    {
        for (const char *id : {"real-violins", "real-cellos", "real-trumpet", "real-horn", "real-saxophone", "real-flute", "real-clarinet", "real-pipeorgan"}) {
            Song s = Song::makeEmpty(1, 64);
            s.addInstrument(makeStarterSound(id));
            for (int note = 37; note <= 85; note += 6) {
                Player player;
                player.setSong(std::make_shared<Song>(s));
                player.previewOn(1, 1, note);
                const auto out = play(player, 6);
                double low = 1, high = 0;
                for (double t = 1; t < 5.5; t += 0.25) {
                    const double level = loudness(out, t, t + 0.5);
                    low = std::min(low, level);
                    high = std::max(high, level);
                }
                QVERIFY2(low > high * 0.4, qPrintable(QString("%1, note %2: %3 to %4").arg(id, noteName(note)).arg(low).arg(high)));
            }
        }
    }

    void anyEffectIsSafe()
    {
        // Random notes and effects: nothing may crash, hang or explode.
        std::minstd_rand rng(7);
        for (int round = 0; round < 12; ++round) {
            Song s = Song::makeEmpty(8, 64);
            for (const char *id : {"kick", "bell", "strings", "sawbass", "drumkit"}) s.addInstrument(makeStarterSound(id));
            Pattern &p = s.editPattern(0);
            for (int r = 0; r < 64; ++r) for (int c = 0; c < 8; ++c) {
                Cell &cell = p.at(r, c);
                if (rng() % 3 == 0) { cell.note = rng() % 9 == 0 ? uint8_t(kNoteOff) : uint8_t(1 + rng() % 120); cell.instr = uint8_t(rng() % 7); }
                if (rng() % 3 == 0) { cell.volCmd = VolCmd(1 + rng() % 10); cell.vol = uint8_t(int(rng() % 65) % (volCmdMax(cell.volCmd) + 1)); }
                if (rng() % 2) { cell.effect = uint8_t(1 + rng() % 26); cell.param = uint8_t(rng() % 256); if (cell.effectLetter() == 'T' && cell.param < 32) cell.param = 32; }
            }
            Player player;
            player.setSong(std::make_shared<Song>(s));
            player.playSong();
            for (float v : play(player, 4)) QVERIFY(std::isfinite(v) && std::abs(v) <= 1.0f);
        }
    }

    // --- files ---
    void nativeRoundTrip()
    {
        Song s = makeDemoSong();
        s.channels[2].muted = true;
        s.editPattern(1).name = QString::fromUtf8("Ünïcode ♥");
        QStringList w;
        const Song t = Files::readLavender(Files::toLavender(s));
        QCOMPARE(difference(s, t, true), QString());
    }

    void impulseTrackerRoundTrip()
    {
        const Song s = makeDemoSong();
        QStringList w;
        const QByteArray bytes = Files::toImpulseTracker(s, &w);
        QVERIFY2(w.isEmpty(), qPrintable(w.join('\n')));
        const Song t = Files::readImpulseTracker(bytes, w);
        QVERIFY2(w.isEmpty(), qPrintable(w.join('\n')));
        QCOMPARE(difference(s, t, false), QString());
    }

    void compressedSamples()
    {
        Song s = Song::makeEmpty(1, 16);
        s.addInstrument(makeStarterSound("snare"));
        const QByteArray plain = Files::toImpulseTracker(s, nullptr);
        std::minstd_rand rng(3);
        for (bool is16 : {false, true}) for (bool twice : {false, true}) {
            std::vector<int> wave;             // quiet, loud and noisy parts
            for (int i = 0; i < 70000; ++i) {
                const double v = std::sin(i * 0.05) * (i % 9000) / 9000.0 * 0.9 + (i > 40000 ? (int(rng() % 2001) - 1000) / 12000.0 : 0);
                wave.push_back(int(std::lround(v * (is16 ? 32767 : 127))));
            }
            QStringList w;
            const Song t = Files::readImpulseTracker(Build::withCompressedSample(plain, wave, is16, twice, 5), w);
            const auto &pcm = t.instrument(1)->samples[0].data->pcm;
            QCOMPARE(pcm.size(), wave.size());
            for (size_t i = 0; i < wave.size(); ++i) QCOMPARE(int(pcm[i]), is16 ? wave[i] : wave[i] * 256);
        }
    }

    void proTracker()
    {
        const LoadResult r = Files::loadSong(Build::mod([](int row, int c) {
            Build::Note n;
            if (row == 0) n = {12 + c, 1, -1, c == 1 ? 0xC : 0, c == 1 ? 32 : 0};
            if (row == 8 && c == 0) n.fx = 0xA, n.param = 0x03;
            if (row == 16 && c == 0) n.fx = 0xF, n.param = 0x03;
            if (row == 20 && c == 0) n.fx = 0xD, n.param = 0x12;
            return n;
        }));
        QVERIFY2(r.song, qPrintable(r.error));
        const Song &s = *r.song;
        QCOMPARE(s.title, QString("test module"));
        QCOMPARE(s.numChannels(), 4);
        const Pattern &p = *s.pattern(0);
        QCOMPARE(int(p.at(0, 0).note), kNoteMiddleC);
        QCOMPARE(int(p.at(0, 3).note), kNoteMiddleC + 3);
        QCOMPARE(p.at(0, 1).volCmd, VolCmd::Volume);
        QCOMPARE(int(p.at(0, 1).vol), 32);
        QCOMPARE(p.at(8, 0).effectLetter(), 'D');
        QCOMPARE(int(p.at(8, 0).param), 3);
        QCOMPARE(p.at(16, 0).effectLetter(), 'A');
        QCOMPARE(p.at(20, 0).effectLetter(), 'C');
        QCOMPARE(int(p.at(20, 0).param), 12);
        QCOMPARE(s.instrument(1)->samples[0].frames(), 4096);
        QVERIFY(s.instrument(1)->samples[0].loop.active());
        // Channels 1 and 4 are on the left, 2 and 3 on the right.
        QVERIFY(s.channels[0].panning < 32 && s.channels[1].panning > 32 && s.channels[3].panning < 32);
    }

    void screamTracker()
    {
        const LoadResult r = Files::loadSong(Build::s3m([](int row, int c) {
            Build::Note n;
            if (row == 0) n = {12 + c, 1, c == 1 ? 20 : -1, 0, 0};
            if (row == 4 && c == 2) n.fx = 8, n.param = 0x46;
            if (row == 9 && c == 0) n.fx = 3, n.param = 0x10;
            return n;
        }));
        QVERIFY2(r.song, qPrintable(r.error));
        const Pattern &p = *r.song->pattern(0);
        QCOMPARE(int(p.at(0, 0).note), kNoteMiddleC);
        QCOMPARE(int(p.at(0, 1).vol), 20);
        QCOMPARE(p.at(4, 2).effectLetter(), 'H');
        QCOMPARE(int(p.at(9, 0).param), 10);   // stored as decimal digits
        QCOMPARE(r.song->instrument(1)->samples[0].c5speed, 8363);
        QCOMPARE(int(r.song->instrument(1)->samples[0].data->pcm[8]) >> 8, int(Build::tone()[8]));
    }

    void fastTracker()
    {
        for (bool wide : {false, true}) {
            const LoadResult r = Files::loadSong(Build::xm([](int row, int c) {
                Build::Note n;
                if (row == 0) n = {12 + c, 1, c == 1 ? 0x10 + 20 : -1, 0, 0};
                if (row == 4 && c == 2) n.fx = 4, n.param = 0x46;
                return n;
            }, 6, true, wide));
            QVERIFY2(r.song, qPrintable(r.error));
            QCOMPARE(r.song->numChannels(), 6);
            const Pattern &p = *r.song->pattern(0);
            QCOMPARE(int(p.at(0, 0).note), kNoteMiddleC);
            QCOMPARE(int(p.at(0, 1).vol), 20);
            QCOMPARE(p.at(4, 2).effectLetter(), 'H');
            const Instrument &ins = *r.song->instrument(1);
            QVERIFY(ins.volEnv.enabled && ins.volEnv.sustain);
            QCOMPARE(int(ins.samples[0].data->pcm[100]) >> 8, int(Build::tone()[100]));
        }
    }

    void fastTrackerThatEndsEarly()
    {
        // It promises three instruments and has one. That one, and the music, are kept.
        QByteArray file = Build::xm([](int row, int) { return Build::Note{row % 30, 1, -1, 0, 0}; });
        file[72] = 3;
        const LoadResult r = Files::loadSong(file);
        QVERIFY2(r.song, qPrintable(r.error));
        QCOMPARE(int(r.song->instruments.size()), 1);
        QCOMPARE(int(r.song->pattern(0)->at(0, 0).instr), 1);
        QCOMPARE(r.warnings, QStringList("The file ends early: 2 of its 3 instruments are missing."));
    }

    void damagedFiles()
    {
        // Cut short or scrambled files must give an error, never a crash.
        const Song demo = makeDemoSong();
        Song small = sineSong(4, 32);
        small.addInstrument(makeStarterSound("rim"));
        const auto notes = [](int row, int c) { return Build::Note{row % 30, 1, -1, 1 + c, row}; };
        std::minstd_rand rng(11);
        for (const QByteArray &good : {Files::toLavender(small), Files::toImpulseTracker(small, nullptr), Files::toImpulseTracker(demo, nullptr).left(60000), Build::mod(notes), Build::s3m(notes), Build::xm(notes)}) {
            for (int i = 0; i < 60; ++i) {
                QByteArray bad = good;
                if (i % 2) bad.truncate(int(rng() % unsigned(good.size())));
                else for (int k = 0; k < 12; ++k) bad[int(rng() % unsigned(std::min(int(good.size()), 3000)))] = char(rng());
                const LoadResult r = Files::loadSong(bad);
                QVERIFY(r.song || !r.error.isEmpty());
                if (!r.song) continue;
                Player player;
                player.setSong(r.song);
                player.playSong();
                for (float v : play(player, 0.2)) QVERIFY(std::isfinite(v));
            }
        }
        QVERIFY(!Files::loadSong(QByteArray()).song);
        QVERIFY(!Files::loadSong(QByteArray("this is not a song")).song);
    }

    void wavFiles()
    {
        QTemporaryDir dir;
        Sample s = makeStarterSound("snare").samples[0], t;
        QCOMPARE(Files::readWav(Files::sampleToWav(s), t), QString());
        QCOMPARE(t.data->pcm, s.data->pcm);
        QCOMPARE(Files::writeFile(dir.filePath("s.wav"), Files::sampleToWav(s)), QString());
        QCOMPARE(Files::loadSample(dir.filePath("s.wav"), t), QString());
        QCOMPARE(t.frames(), s.frames());
        QVERIFY(!Files::loadSample(dir.filePath("missing.wav"), t).isEmpty());
        QVERIFY(!Files::readWav("RIFF....WAVEjunk", t).isEmpty());
        // ffmpeg, which reads MP3 and others for us, cannot know the size in advance.
        QByteArray streamed = Files::sampleToWav(s);
        streamed.truncate(44 + s.frames() * 2);
        streamed.replace(40, 4, QByteArray(4, char(0xFF)));
        QCOMPARE(Files::readWav(streamed, t), QString());
        QCOMPARE(t.data->pcm, s.data->pcm);
    }

    void exporting()
    {
        QTemporaryDir dir;
        auto s = std::make_shared<Song>(sineSong(3, 32));
        for (int c = 0; c < 3; ++c) { s->editPattern(0).at(0, c).note = uint8_t(kNoteMiddleC + c * 4); s->editPattern(0).at(0, c).instr = 1; s->editPattern(0).at(31, c).note = kNoteCut; }
        const auto go = [](double) { return true; };
        for (int bits : {16, 24, 32}) {
            Files::ExportOptions o;
            o.bits = bits;
            o.normalize = true;
            const QString path = dir.filePath(QString("out%1.wav").arg(bits));
            QCOMPARE(Files::exportWav(s, path, o, go), QString());
            Sample back;
            QCOMPARE(Files::loadSample(path, back), QString());
            QCOMPARE(back.data->channels, 2);
            QVERIFY2(std::abs(back.frames() / 48000.0 - 3.84) < 0.2, qPrintable(QString::number(back.frames())));
            int peak = 0;
            for (int16_t v : back.data->pcm) peak = std::max(peak, std::abs(int(v)));
            QVERIFY2(peak > 30000, qPrintable(QString::number(peak)));
        }
        // A song that repeats for ever fades out and ends.
        s->editPattern(0).at(31, 0).setEffect('B', 0);
        Files::ExportOptions f;
        f.fadeOutSeconds = 2;
        QCOMPARE(Files::exportWav(s, dir.filePath("fade.wav"), f, go), QString());
        Sample back;
        QCOMPARE(Files::loadSample(dir.filePath("fade.wav"), back), QString());
        QVERIFY(std::abs(back.frames() / 48000.0 - 5.84) < 0.2);
        // Cancelling leaves nothing behind.
        QVERIFY(!Files::exportWav(s, dir.filePath("never.wav"), f, [](double) { return false; }).isEmpty());
        QVERIFY(!QFileInfo::exists(dir.filePath("never.wav")));
        QVERIFY(!Files::exportWav(s, dir.filePath("no such folder/x.wav"), f, go).isEmpty());
    }

    void stemsAddUpToTheSong()
    {
        QTemporaryDir dir;
        const auto go = [](double) { return true; };
        Files::ExportOptions o;
        o.bits = 32;
        o.sampleRate = 16000;                                // enough for this, and quick
        // The first is made by us, the other has loud peaks and one sound in many channels.
        for (int number : {0, 6}) {
            const auto song = std::make_shared<Song>(loadDemoSong(demoSongs()[size_t(number)]));
            song->orders.resize(4);
            for (auto by : {Files::StemsBy::Channel, Files::StemsBy::Instrument}) {
                std::vector<Files::Stem> apart, together{{"All", {}}};
                for (const Files::StemPart &p : Files::stemParts(*song, by)) {
                    QVERIFY(p.notes > 0);
                    apart.push_back({QString("%1").arg(p.number), {p.number}});
                    together[0].numbers.push_back(p.number);
                }
                QVERIFY(apart.size() > 3);
                QStringList files, one;
                QCOMPARE(Files::exportStems(song, dir.path(), by, apart, o, go, &files), QString());
                QCOMPARE(Files::exportStems(song, dir.path(), by, together, o, go, &one), QString());
                QVERIFY(files.size() > 3 && one.size() == 1);
                const std::vector<float> whole = floats(one[0]);
                std::vector<float> sum(whole.size(), 0.0f);
                for (const QString &f : files) {
                    const std::vector<float> part = floats(f);
                    QCOMPARE(part.size(), sum.size());
                    float peak = 0;
                    for (size_t i = 0; i < part.size(); ++i) { sum[i] += part[i]; peak = std::max(peak, std::abs(part[i])); }
                    QVERIFY2(peak > 0 && peak < 0.99f, qPrintable(f));
                }
                float worst = 0, peak = 0;
                for (size_t i = 0; i < sum.size(); ++i) { worst = std::max(worst, std::abs(sum[i] - whole[i])); peak = std::max(peak, std::abs(whole[i])); }
                QVERIFY2(worst < 1e-5f, qPrintable(QString("off by %1").arg(double(worst))));
                QVERIFY2(std::abs(peak - 0.98f) < 1e-3f, qPrintable(QString::number(double(peak))));
            }
        }
    }

    void choosingStems()
    {
        QTemporaryDir dir;
        const auto go = [](double) { return true; };
        auto s = std::make_shared<Song>(sineSong(5, 16));
        s->addInstrument(sineInstrument());
        s->instruments[0]->name = "  Bass ";
        s->instruments[1]->name = "Lead";
        s->channels[1].name = "Tune";
        s->channels[3].muted = true;
        for (int c : {0, 1, 3, 4}) { s->editPattern(0).at(0, c).note = uint8_t(kNoteMiddleC + c * 3); s->editPattern(0).at(0, c).instr = uint8_t(c == 1 ? 2 : 1); }
        s->editPattern(0).at(8, 1).note = kNoteMiddleC;      // without a number: still the lead
        s->editPattern(0).at(0, 4).volCmd = VolCmd::Volume;  // there, but silent
        s->editPattern(0).at(0, 4).vol = 0;

        const auto channels = Files::stemParts(*s, Files::StemsBy::Channel);
        QCOMPARE(int(channels.size()), 4);
        QCOMPARE(channels[0].name, QString("Bass"));         // the sound it plays most
        QCOMPARE(channels[1].name, QString("Tune"));
        QCOMPARE(channels[1].notes, 2);
        QVERIFY(channels[2].number == 4 && channels[2].muted && !channels[1].muted);
        const auto sounds = Files::stemParts(*s, Files::StemsBy::Instrument);
        QCOMPARE(int(sounds.size()), 2);
        QCOMPARE(sounds[0].notes, 2);                        // not the muted one
        QCOMPARE(sounds[1].notes, 2);

        // Two together, a muted one that was asked for, and a silent one.
        QStringList files;
        const Files::ExportOptions o;
        QCOMPARE(Files::exportStems(s, dir.path(), Files::StemsBy::Channel, {{"Both", {1, 2}}, {"Muted", {4}}, {"Silent", {5}}}, o, go, &files), QString());
        QCOMPARE(files, QStringList({dir.filePath("Both.wav"), dir.filePath("Muted.wav")}));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList({"Both.wav", "Muted.wav"}));
        QVERIFY(!Files::exportStems(s, dir.path(), Files::StemsBy::Channel, {{"Silent", {5}}}, o, go).isEmpty());
        QVERIFY(s->channels[3].muted);                       // the song itself is left alone

        // Everything in one file is the same as the ordinary export.
        Files::ExportOptions exact;
        exact.bits = 32;
        exact.normalize = true;
        QCOMPARE(Files::exportWav(s, dir.filePath("song.wav"), exact, go), QString());
        QStringList all;
        QCOMPARE(Files::exportStems(s, dir.path(), Files::StemsBy::Instrument, {{"stems", {1, 2}}}, exact, go, &all), QString());
        const std::vector<float> a = floats(dir.filePath("song.wav")), b = floats(all[0]);
        QCOMPARE(a.size(), b.size());
        for (size_t i = 0; i < a.size(); ++i) QVERIFY(std::abs(a[i] - b[i]) < 1e-5f);
        for (const char *name : {"song.wav", "stems.wav"}) QVERIFY(QFile::remove(dir.filePath(name)));

        // Cancelling, even near the end, keeps the old files and adds none.
        const QByteArray before = bytesOf(files[0]);
        for (double when : {0.2, 0.9}) {
            QVERIFY(!Files::exportStems(s, dir.path(), Files::StemsBy::Channel, {{"Both", {1}}, {"New", {2}}}, o, [&](double p) { return p < when; }).isEmpty());
            QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList({"Both.wav", "Muted.wav"}));
            QCOMPARE(bytesOf(files[0]), before);
        }
        QVERIFY(!Files::exportStems(s, dir.filePath("missing"), Files::StemsBy::Channel, {{"Both", {1}}}, o, go).isEmpty());

        QCOMPARE(Files::safeFileName("01 AC/DC: \"loud\"?"), QString("01 AC DC loud"));
        QCOMPARE(Files::safeFileName("..hidden.. "), QString("hidden"));
        QCOMPARE(Files::safeFileName(QString::fromUtf8("Fl\u00f6te")), QString::fromUtf8("Fl\u00f6te"));
    }

    void tuning()
    {
        std::vector<double> wave(22050);
        for (size_t i = 0; i < wave.size(); ++i) wave[i] = 0.6 * std::sin(double(i) * 2 * M_PI * 220 / 44100) + 0.2 * std::sin(double(i) * 2 * M_PI * 440 / 44100);
        const double hz = SampleOps::detectPitch(*SampleOps::fromFloats(wave), 44100);
        QVERIFY2(std::abs(hz - 220) < 1, qPrintable(QString::number(hz)));
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
