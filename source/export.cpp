// Writes what the website shows about the program, taken from the program itself.
// It opens windows to photograph them; build.sh gives it a screen of its own.
//   export <folder> [song]   everything. The song is for the player on the front
//                            page; without one, it is the program's demo song.
//   export --check <song>    whether the program can open a song file
#include "app/commands.h"
#include "app/dialogs.h"
#include "app/effect_chooser.h"
#include "app/main_window.h"
#include "app/manual.h"
#include "app/pattern_view.h"
#include "app/session.h"
#include "app/theme.h"
#include "core/demo_song.h"
#include "io/demo_songs.h"
#include "core/effects.h"
#include "core/starter_sounds.h"
#include "engine/player.h"
#include "io/files.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <cstdio>
#include <future>

static void wait(int ms)
{
    QElapsedTimer t;
    for (t.start(); t.elapsed() < ms;) QApplication::processEvents(QEventLoop::AllEvents, 20);
}

static QString two(int n) { return QString::number(n).rightJustified(2, '0'); }

static QJsonObject themeColors(bool dark, int patterns)
{
    Theme::apply(dark);
    const Theme &t = Theme::current();
    QJsonObject o{
        {"window", t.window.name()}, {"panel", t.panel.name()}, {"raised", t.raised.name()}, {"line", t.line.name()},
        {"text", t.text.name()}, {"dim", t.dim.name()}, {"accent", t.accent.name()}, {"accent-text", t.accentText.name()},
        {"note", t.note.name()}, {"instrument", t.instrument.name()}, {"volume", t.volume.name()}, {"effect", t.effect.name()},
        {"row-beat", t.rowBeat.name()}, {"row-bar", t.rowBar.name()}, {"playing", t.playing.name()},
        {"good", t.good.name()}, {"warn", t.warn.name()}, {"bad", t.bad.name()}};
    for (int i = 0; i < patterns; ++i) o[QString("chip-%1").arg(i)] = Theme::chip(i).name();
    return o;
}

// When each row starts, by playing the song without listening to it. Songs can
// change their speed, jump and leave patterns early, so counting is not enough.
static QJsonArray rowTimes(const Song &song)
{
    const int rate = 48000, step = 48;          // a thousandth of a second
    Player player(rate);
    player.setSong(std::make_shared<Song>(song));
    player.setStopWhenLooping(true);
    player.playSong();
    QJsonArray times;
    std::vector<float> sound(step * 2);
    int order = -1, row = -1;
    for (int i = 0; i < 1800 * rate / step; ++i) {
        player.render(sound.data(), step);
        const PlayPosition p = player.position();
        if (!player.isPlaying()) break;
        if (p.order == order && p.row == row) continue;
        order = p.order, row = p.row;
        times.append(QJsonArray{i, order, row});
    }
    return times;
}

static QJsonObject demoData(const Song &song)
{
    QJsonArray channels, orders, patterns, instruments;
    QJsonObject notes, volumes, effects;
    for (const ChannelInfo &c : song.channels) channels.append(c.name);
    for (uint8_t o : song.orders) orders.append(int(o));
    for (const auto &i : song.instruments) instruments.append(i->name.isEmpty() ? QString("(no name)") : i->name);
    for (int number = 0; number < int(song.patterns.size()); ++number) {
        const auto &p = song.patterns[size_t(number)];
        QJsonArray cells;
        for (int r = 0; r < p->rows(); ++r)
            for (int c = 0; c < p->channels(); ++c) {
                const Cell &x = p->at(r, c);
                if (x.isEmpty()) continue;
                QString note, vol, fx;
                if (x.note) { note = noteName(x.note); notes[note] = describeNote(x.note); }
                if (x.volCmd != VolCmd::None) { vol = QChar(volCmdLetter(x.volCmd)) + two(x.vol); volumes[vol] = describeVolume(x.volCmd, x.vol, song.speed); }
                if (x.effect) {
                    fx = effectCode(x.effectLetter(), x.param);
                    const EffectInfo *info = findEffect(x.effectLetter(), x.param);
                    effects[fx] = QJsonArray{info ? info->name : QString("Effect"), describeEffect(x.effectLetter(), x.param, song.speed)};
                }
                cells.append(QJsonArray{r, c, note, x.instr ? two(x.instr) : QString(), vol, fx});
            }
        patterns.append(QJsonObject{{"name", p->name.isEmpty() ? QString("Pattern %1").arg(number) : p->name}, {"rows", p->rows()}, {"cells", cells}});
    }
    return {{"title", song.title}, {"times", rowTimes(song)}, {"channels", channels}, {"orders", orders},
            {"patterns", patterns}, {"instruments", instruments}, {"notes", notes}, {"volumes", volumes}, {"effects", effects}};
}

int main(int argc, char **argv)
{
    qputenv("SDL_AUDIODRIVER", "dummy");
    qputenv("QT_SCALE_FACTOR", "2");           // sharp on every screen
    QTemporaryDir home;                        // never touch the settings of the person who runs this
    qputenv("XDG_DATA_HOME", home.path().toUtf8());
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, home.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home.path());
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QApplication::setOrganizationName("LavenderTracker");
    QApplication::setApplicationName("LavenderTracker");
    QApplication::setApplicationDisplayName({});
    QApplication::setApplicationVersion(LAVENDER_VERSION);
    QApplication::setFont(QFont("Noto Sans", 10));

    if (argc == 3 && QString(argv[1]) == "--check") {
        const LoadResult r = Files::loadSong(QString::fromLocal8Bit(argv[2]));
        if (!r.song) { std::printf("cannot open it: %s\n", qPrintable(r.error)); return 1; }
        const Song &s = *r.song;
        std::printf("%s: \"%s\", %d channels, %d patterns, %d instruments, tempo %d\n", qPrintable(r.format), qPrintable(s.title),
                    s.numChannels(), int(s.patterns.size()), int(s.instruments.size()), s.tempo);
        for (const auto &i : s.instruments)
            for (const Sample &x : i->samples)
                std::printf("  %s: %d frames, %d channel(s), %d Hz, loop %d\n", qPrintable(i->name), x.frames(), x.data ? x.data->channels : 0, x.c5speed, int(x.loop.mode));
        return 0;
    }
    if (argc < 2) { std::fprintf(stderr, "Usage: export <folder> [song...]\n"); return 2; }
    QDir out(argv[1]);
    out.mkpath("shots");

    const Song demo = makeDemoSong();
    std::vector<Song> shown;                   // the songs for the front page
    for (int i = 2; i < argc; ++i) {
        const LoadResult r = Files::loadSong(QString::fromLocal8Bit(argv[i]));
        if (!r.song) { std::fprintf(stderr, "Cannot open the song %s: %s\n", argv[i], qPrintable(r.error)); return 1; }
        shown.push_back(*r.song);
    }
    if (shown.empty()) shown.push_back(demo);
    const QString songPath = out.filePath("lavender-fields.lavender");
    QString error = Files::writeFile(songPath, Files::toLavender(demo));
    Files::ExportOptions options;
    options.bits = 16;
    options.normalize = true;
    QJsonArray songs;
    int patterns = 0;
    std::vector<std::future<QString>> recordings;
    for (size_t i = 0; i < shown.size(); ++i)
        recordings.push_back(std::async(std::launch::async, [&, i] {
            return Files::exportWav(std::make_shared<Song>(shown[i]), out.filePath(QString("song-%1.wav").arg(i)), options, [](double) { return true; });
        }));
    for (size_t i = 0; i < shown.size(); ++i) {
        const QString problem = recordings[i].get();
        if (error.isEmpty()) error = problem;
        songs.append(demoData(shown[i]));
        patterns = std::max(patterns, int(shown[i].patterns.size()));
    }
    if (!error.isEmpty()) { std::fprintf(stderr, "%s\n", qPrintable(error)); return 1; }

    QJsonObject root{{"version", LAVENDER_VERSION}, {"songs", songs}, {"own", argc == 2}};
    root["theme"] = QJsonObject{{"light", themeColors(false, patterns)}, {"dark", themeColors(true, patterns)}};
    QJsonArray others;                         // songs in the program that are not ours
    for (const DemoSong &d : demoSongs())
        if (d.rights != DemoSong::Ours) others.append(QJsonObject{{"title", d.title}, {"composer", d.rights == DemoSong::NobodyKnows ? "an unknown musician" : d.composer}, {"free", d.rights == DemoSong::PublicDomain}});
    root["others"] = others;
    QJsonArray sounds;
    for (const StarterSound &s : starterSounds())
        sounds.append(QJsonObject{{"id", s.id}, {"name", s.name}, {"category", s.category}, {"text", s.description}});
    root["sounds"] = sounds;

    for (const bool dark : {true, false}) {
        Theme::apply(dark);
        MainWindow w;
        w.resize(1240, 780);
        w.show();
        w.begin(songPath);
        wait(200);
        Session *s = w.session();
        const auto shot = [&](QWidget *of, const QString &name) {
            const QString file = out.filePath(QString("shots/%1-%2.png").arg(name, dark ? "dark" : "light"));
            if (!of->grab().save(file)) std::fprintf(stderr, "Could not write %s\n", qPrintable(file));
        };
        if (dark) {
            QJsonArray pages, keys;
            for (const ManualPage &p : Manual::pages())
                pages.append(QJsonObject{{"id", p.id}, {"title", p.title}, {"html", Manual::html(p.id, *w.commands())}});
            for (const QString &id : w.commands()->ids())
                if (const QString k = w.commands()->keyText(id); !k.isEmpty()) keys.append(k);
            root["manual"] = pages;
            root["keys"] = keys;
        }
        // The first verse, while it plays. The Helper explains a cell that uses all four columns.
        s->goToOrder(1);
        w.patternView()->setCursor(6, 2, NoteField);
        s->playFromCursor();
        wait(1500);
        shot(&w, "pattern");
        w.resize(1360, 840);
        w.pages()->setCurrentIndex(3);
        wait(1200);
        shot(&w, "mixer");
        s->stop();
        s->setInstrument(10);
        w.pages()->setCurrentIndex(1);
        wait(300);
        shot(&w, "sound");
        s->setInstrument(5);
        w.pages()->setCurrentIndex(2);
        wait(300);
        shot(&w, "instrument");
        w.pages()->setCurrentIndex(0);

        w.patternView()->setCursor(7, 8, EffectField_);
        EffectChooser chooser(s, w.patternView(), &w);
        static_cast<QDialog &>(chooser).show();
        wait(200);
        shot(&chooser, "effects");
        static_cast<QDialog &>(chooser).hide();
        s->markSaved({});
    }

    appIcon().pixmap(128, 128).save(out.filePath("icon.png"));   // 256 pixels wide, see QT_SCALE_FACTOR

    QFile f(out.filePath("data.json"));
    if (!f.open(QIODevice::WriteOnly)) return 1;
    f.write(QJsonDocument(root).toJson());
    return 0;
}
