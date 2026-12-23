// The .lavender format.
//
//   "LAVENDER"  8 bytes
//   version     u32
//   the rest    compressed with zlib (Qt's qCompress), containing:
//     u32 length + JSON      everything except the sound data
//     u32 length + samples   once per sound: 16-bit little-endian PCM
//
// Samples in the JSON refer to sounds by index, so a sound that is shared
// between instruments is stored once. Unknown JSON keys are ignored, which
// lets newer versions add things without locking out older ones.
#include "files.h"

#include <QBuffer>
#include <QDataStream>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QtEndian>
#include <cstring>
#include <map>

namespace Files {

const char *const kSongExtension = "lavender";
static const char kMagic[] = "LAVENDER";
static constexpr quint32 kVersion = 1;

static QJsonObject loopToJson(const Loop &l)
{
    return {{"mode", int(l.mode)}, {"start", l.start}, {"end", l.end}};
}

static Loop loopFromJson(const QJsonObject &o)
{
    return {LoopMode(qBound(0, o["mode"].toInt(), 2)), o["start"].toInt(), o["end"].toInt()};
}

static QJsonObject envToJson(const Envelope &e)
{
    QJsonArray pts;
    for (const EnvPoint &p : e.points) pts.append(QJsonArray{p.tick, p.value});
    return {{"on", e.enabled}, {"loop", e.loop}, {"sustain", e.sustain}, {"carry", e.carry},
            {"loopStart", e.loopStart}, {"loopEnd", e.loopEnd},
            {"susStart", e.susStart}, {"susEnd", e.susEnd}, {"points", pts}};
}

static Envelope envFromJson(const QJsonObject &o, int minValue)
{
    Envelope e;
    e.enabled = o["on"].toBool();
    e.loop = o["loop"].toBool();
    e.sustain = o["sustain"].toBool();
    e.carry = o["carry"].toBool();
    e.loopStart = o["loopStart"].toInt();
    e.loopEnd = o["loopEnd"].toInt();
    e.susStart = o["susStart"].toInt();
    e.susEnd = o["susEnd"].toInt();
    for (const QJsonValue &v : o["points"].toArray())
        e.points.push_back({v.toArray().at(0).toInt(), v.toArray().at(1).toInt()});
    e.sanitize(minValue, minValue == 0 ? 64 : 32);
    return e;
}

QByteArray toLavender(const Song &song)
{
    std::vector<SampleDataPtr> sounds;
    std::map<const SampleData *, int> soundIndex;

    QJsonArray channels, patterns, instruments, orders;
    for (const ChannelInfo &c : song.channels)
        channels.append(QJsonObject{{"name", c.name}, {"volume", c.volume}, {"pan", c.panning},
                                    {"surround", c.surround}, {"muted", c.muted}});
    for (uint8_t o : song.orders) orders.append(int(o));
    for (const auto &p : song.patterns) {
        // Only cells that hold something: [row, channel, note, instrument,
        // volume command, volume, effect, parameter].
        QJsonArray cells;
        for (int r = 0; r < p->rows(); ++r)
            for (int c = 0; c < p->channels(); ++c) {
                const Cell &x = p->at(r, c);
                if (!x.isEmpty())
                    cells.append(QJsonArray{r, c, x.note, x.instr, int(x.volCmd), x.vol, x.effect, x.param});
            }
        patterns.append(QJsonObject{{"name", p->name}, {"rows", p->rows()}, {"cells", cells}});
    }
    for (const auto &ins : song.instruments) {
        QJsonArray samples, keymap;
        for (const Sample &s : ins->samples) {
            int index = -1;
            if (s.data) {
                const auto [it, fresh] = soundIndex.try_emplace(s.data.get(), int(sounds.size()));
                if (fresh) sounds.push_back(s.data);
                index = it->second;
            }
            samples.append(QJsonObject{
                {"name", s.name}, {"sound", index}, {"channels", s.data ? s.data->channels : 1},
                {"c5speed", s.c5speed}, {"volume", s.volume}, {"globalVolume", s.globalVolume},
                {"pan", s.panning}, {"loop", loopToJson(s.loop)}, {"sustain", loopToJson(s.sustain)},
                {"vibrato", QJsonArray{s.vibSpeed, s.vibDepth, s.vibRate, s.vibWave}}});
        }
        for (const KeyMapEntry &k : ins->keymap) { keymap.append(k.note); keymap.append(k.sample); }
        instruments.append(QJsonObject{
            {"name", ins->name}, {"samples", samples}, {"keymap", keymap},
            {"globalVolume", ins->globalVolume}, {"pan", ins->panning}, {"fadeOut", ins->fadeOut},
            {"newNote", int(ins->nna)}, {"dupCheck", int(ins->dupCheck)}, {"dupAction", int(ins->dupAction)},
            {"pitchPan", QJsonArray{ins->pitchPanSep, ins->pitchPanCenter}},
            {"random", QJsonArray{ins->randomVolume, ins->randomPanning}},
            {"filter", QJsonArray{ins->cutoff, ins->resonance}},
            {"volEnv", envToJson(ins->volEnv)}, {"panEnv", envToJson(ins->panEnv)},
            {"pitchEnv", envToJson(ins->pitchEnv)}, {"pitchEnvIsFilter", ins->pitchEnvIsFilter}});
    }
    const QJsonObject root{
        {"title", song.title}, {"message", song.message}, {"speed", song.speed}, {"tempo", song.tempo},
        {"globalVolume", song.globalVolume}, {"mixVolume", song.mixVolume}, {"separation", song.separation},
        {"linearSlides", song.linearSlides}, {"oldEffects", song.oldEffects}, {"compatGxx", song.compatGxx},
        {"rowsPerBeat", song.rowsPerBeat}, {"rowsPerBar", song.rowsPerBar},
        {"channels", channels}, {"orders", orders}, {"patterns", patterns}, {"instruments", instruments}};

    QByteArray body;
    QDataStream out(&body, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    const auto block = [&out](const char *data, int size) {
        out << quint32(size);
        out.writeRawData(data, size);
    };
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    block(json.constData(), json.size());
    for (const SampleDataPtr &s : sounds) {
        QByteArray raw(int(s->pcm.size() * 2), Qt::Uninitialized);
        for (size_t i = 0; i < s->pcm.size(); ++i) qToLittleEndian(s->pcm[i], raw.data() + i * 2);
        block(raw.constData(), raw.size());
    }

    QByteArray file(kMagic, 8);
    quint32 version = qToLittleEndian(kVersion);
    file.append(reinterpret_cast<const char *>(&version), 4);
    file.append(qCompress(body, 6));
    return file;
}

Song readLavender(const QByteArray &bytes)
{
    if (!bytes.startsWith(kMagic)) throw QString("This is not a Lavender Tracker song.");
    ByteReader head(bytes);
    head.seek(8);
    if (head.u32() > kVersion)
        throw QString("This song was made with a newer version of Lavender Tracker. Please update the program to open it.");
    const QByteArray body = qUncompress(bytes.mid(12));
    if (body.isEmpty()) throw QString("The file is damaged: its contents could not be unpacked.");

    ByteReader in(body);
    QJsonParseError parse{};
    const QByteArray json = in.bytes(in.u32());
    const QJsonObject root = QJsonDocument::fromJson(json, &parse).object();
    if (parse.error != QJsonParseError::NoError) throw QString("The file is damaged: %1.").arg(parse.errorString());
    std::vector<QByteArray> raw;
    while (!in.atEnd()) raw.push_back(in.bytes(in.u32()));
    std::map<int, SampleDataPtr> sounds;

    Song song;
    song.title = root["title"].toString();
    song.message = root["message"].toString();
    song.speed = qBound(1, root["speed"].toInt(6), 255);
    song.tempo = qBound(32, root["tempo"].toInt(125), 255);
    song.globalVolume = qBound(0, root["globalVolume"].toInt(128), 128);
    song.mixVolume = qBound(0, root["mixVolume"].toInt(64), 128);
    song.separation = qBound(0, root["separation"].toInt(128), 128);
    song.linearSlides = root["linearSlides"].toBool(true);
    song.oldEffects = root["oldEffects"].toBool();
    song.compatGxx = root["compatGxx"].toBool();
    song.rowsPerBeat = qBound(1, root["rowsPerBeat"].toInt(4), 64);
    song.rowsPerBar = qBound(1, root["rowsPerBar"].toInt(16), 256);

    for (const QJsonValue &v : root["channels"].toArray()) {
        const QJsonObject o = v.toObject();
        ChannelInfo c;
        c.name = o["name"].toString();
        c.volume = qBound(0, o["volume"].toInt(64), 64);
        c.panning = qBound(0, o["pan"].toInt(32), 64);
        c.surround = o["surround"].toBool();
        c.muted = o["muted"].toBool();
        song.channels.push_back(c);
    }
    const int nch = song.numChannels();
    if (nch < 1 || nch > kMaxChannels) throw QString("The file is damaged: it has %1 channels.").arg(nch);

    for (const QJsonValue &v : root["patterns"].toArray()) {
        const QJsonObject o = v.toObject();
        auto p = std::make_shared<Pattern>(qBound(1, o["rows"].toInt(64), kMaxRows), nch);
        p->name = o["name"].toString();
        for (const QJsonValue &cv : o["cells"].toArray()) {
            const QJsonArray a = cv.toArray();
            const int r = a.at(0).toInt(-1), c = a.at(1).toInt(-1);
            if (!p->contains(r, c)) continue;
            Cell &x = p->at(r, c);
            const int note = a.at(2).toInt();
            x.note = isRealNote(note) || (isSpecialNote(note) && note < 256) ? uint8_t(note) : kNoteNone;
            x.instr = uint8_t(qBound(0, a.at(3).toInt(), kMaxInstruments));
            x.volCmd = VolCmd(qBound(0, a.at(4).toInt(), int(VolCmd::Vibrato)));
            x.vol = uint8_t(qBound(0, a.at(5).toInt(), volCmdMax(x.volCmd)));
            x.effect = uint8_t(qBound(0, a.at(6).toInt(), 26));
            x.param = uint8_t(a.at(7).toInt());
        }
        song.patterns.push_back(p);
    }
    if (song.patterns.empty()) song.patterns.push_back(std::make_shared<Pattern>(64, nch));
    for (const QJsonValue &v : root["orders"].toArray()) song.orders.push_back(uint8_t(v.toInt()));
    if (song.orders.empty()) song.orders.push_back(0);

    for (const QJsonValue &v : root["instruments"].toArray()) {
        const QJsonObject o = v.toObject();
        auto ins = std::make_shared<Instrument>();
        ins->name = o["name"].toString();
        for (const QJsonValue &sv : o["samples"].toArray()) {
            const QJsonObject so = sv.toObject();
            Sample s;
            s.name = so["name"].toString();
            const int index = so["sound"].toInt(-1);
            if (index >= 0 && index < int(raw.size())) {
                SampleDataPtr &shared = sounds[index];
                if (!shared) {
                    auto d = std::make_shared<SampleData>();
                    const QByteArray &b = raw[size_t(index)];
                    d->channels = qBound(1, so["channels"].toInt(1), 2);
                    d->pcm.resize(size_t(b.size() / 2 / d->channels * d->channels));
                    for (size_t i = 0; i < d->pcm.size(); ++i) d->pcm[i] = qFromLittleEndian<qint16>(b.constData() + i * 2);
                    shared = d;
                }
                s.data = shared;
            }
            s.c5speed = qBound(100, so["c5speed"].toInt(44100), 10000000);
            s.volume = qBound(0, so["volume"].toInt(64), 64);
            s.globalVolume = qBound(0, so["globalVolume"].toInt(64), 64);
            s.panning = qBound(-1, so["pan"].toInt(-1), 64);
            s.loop = loopFromJson(so["loop"].toObject());
            s.sustain = loopFromJson(so["sustain"].toObject());
            s.clampLoops();
            const QJsonArray vib = so["vibrato"].toArray();
            s.vibSpeed = qBound(0, vib.at(0).toInt(), 64);
            s.vibDepth = qBound(0, vib.at(1).toInt(), 64);
            s.vibRate = qBound(0, vib.at(2).toInt(), 255);
            s.vibWave = qBound(0, vib.at(3).toInt(), 3);
            ins->samples.push_back(s);
        }
        const QJsonArray map = o["keymap"].toArray();
        for (int i = 0; i < kNumNotes && i * 2 + 1 < map.size(); ++i)
            ins->keymap[size_t(i)] = {uint8_t(qBound<int>(kNoteMin, map.at(i * 2).toInt(i + 1), kNoteMax)),
                                      uint8_t(qBound(0, map.at(i * 2 + 1).toInt(), 255))};
        ins->globalVolume = qBound(0, o["globalVolume"].toInt(128), 128);
        ins->panning = qBound(-1, o["pan"].toInt(-1), 64);
        ins->fadeOut = qBound(0, o["fadeOut"].toInt(), 256);
        ins->nna = NewNoteAction(qBound(0, o["newNote"].toInt(), 3));
        ins->dupCheck = DupCheck(qBound(0, o["dupCheck"].toInt(), 3));
        ins->dupAction = DupAction(qBound(0, o["dupAction"].toInt(), 2));
        ins->pitchPanSep = qBound(-32, o["pitchPan"].toArray().at(0).toInt(), 32);
        ins->pitchPanCenter = qBound(0, o["pitchPan"].toArray().at(1).toInt(60), 119);
        ins->randomVolume = qBound(0, o["random"].toArray().at(0).toInt(), 100);
        ins->randomPanning = qBound(0, o["random"].toArray().at(1).toInt(), 64);
        ins->cutoff = qBound(-1, o["filter"].toArray().at(0).toInt(-1), 127);
        ins->resonance = qBound(-1, o["filter"].toArray().at(1).toInt(-1), 127);
        ins->volEnv = envFromJson(o["volEnv"].toObject(), 0);
        ins->panEnv = envFromJson(o["panEnv"].toObject(), -32);
        ins->pitchEnv = envFromJson(o["pitchEnv"].toObject(), -32);
        ins->pitchEnvIsFilter = o["pitchEnvIsFilter"].toBool();
        song.instruments.push_back(ins);
    }
    return song;
}

QString writeFile(const QString &path, const QByteArray &bytes)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
        return QString("Could not write \"%1\": %2.").arg(path, f.errorString());
    return {};
}

static LoadResult attempt(const QString &format, const std::function<Song(QStringList &)> &reader)
{
    LoadResult r;
    r.format = format;
    try {
        r.song = std::make_shared<Song>(reader(r.warnings));
        // Whatever the file said, hand on a song the rest of the program can
        // rely on: at least one channel, one pattern and one order entry.
        Song &s = *r.song;
        if (s.channels.empty()) s.channels.resize(4);
        if (s.patterns.empty()) s.patterns.push_back(std::make_shared<Pattern>(64, s.numChannels()));
        if (s.orders.empty()) s.orders.push_back(0);
        if (int(s.orders.size()) > kMaxOrders) s.orders.resize(size_t(kMaxOrders));
    } catch (const QString &message) {
        r.song.reset();
        r.error = message;
    } catch (const std::exception &) {
        r.song.reset();
        r.error = "The file is damaged or incomplete.";
    }
    return r;
}

LoadResult loadSong(const QByteArray &b)
{
    if (b.startsWith(kMagic)) return attempt("Lavender Tracker", [&](QStringList &) { return readLavender(b); });
    if (b.startsWith("IMPM")) return attempt("Impulse Tracker (.it)", [&](QStringList &w) { return readImpulseTracker(b, w); });
    if (b.startsWith("Extended Module:")) return attempt("FastTracker 2 (.xm)", [&](QStringList &w) { return readFastTracker(b, w); });
    if (b.mid(44, 4) == "SCRM") return attempt("Scream Tracker 3 (.s3m)", [&](QStringList &w) { return readScreamTracker(b, w); });
    if (b.size() > 1084) return attempt("ProTracker (.mod)", [&](QStringList &w) { return readProTracker(b, w); });
    LoadResult r;
    r.error = "This does not look like a song file. Lavender Tracker can open .lavender, .it, .xm, .s3m and .mod files.";
    return r;
}

LoadResult loadSong(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        LoadResult r;
        r.error = QString("Could not open \"%1\": %2.").arg(path, f.errorString());
        return r;
    }
    return loadSong(f.readAll());
}

} // namespace Files

QString ByteReader::text(int n)
{
    QByteArray b = bytes(n);
    const int zero = b.indexOf('\0');
    if (zero >= 0) b.truncate(zero);
    QString s = QString::fromLatin1(b);
    for (QChar &c : s)
        if (c.unicode() < 32) c = ' ';
    while (s.endsWith(' ')) s.chop(1);
    return s;
}
