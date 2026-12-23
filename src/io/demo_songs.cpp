#include "demo_songs.h"

#include "../core/demo_song.h"
#include "files.h"

#include <QFile>

static void openResources() { Q_INIT_RESOURCE(songs); }

const std::vector<DemoSong> &demoSongs()
{
    static const std::vector<DemoSong> list = {
        {"lavender-fields", "Lavender Fields", "Lavender Tracker", 10, 71, "The best one to start with. Its notes, on the Mixer page, tell you what to look at.", DemoSong::Ours},
        {"dragon-atlas.xm", "dragon atlas", "radix", 16, 147, "Channel 7 turns single notes into chords: its effect J jumps between three notes very quickly.", DemoSong::PublicDomain},
        {"knas.xm", "knas", "zaiko of torment", 4, 92, "Shows how full a song can sound with only 4 channels."},
        {"black-squadron.xm", "Black Squadron", "dalezy", 8, 31, "A short tune that goes round and round, made of tiny sounds."},
        {"caramel-condition.xm", "caramel condition", "ko0x", 32, 181, "A long song with many layers. Scroll sideways to see all of its channels."},
        {"reloaded-keygen-1.xm", "Reloaded Keygen #1", "LHS", 4, 51, "Easy to follow: 4 channels and only 5 patterns, each played twice."},
        {"unreeeal-superhero-3.xm", "unreeeal superhero 3", "rez and kenet", 10, 128, "Some channels repeat another one three rows later. That is how trackers make an echo."},
        {"you-can-do-it-but.xm", "You can do it but...", "Zabutom and Dubmood", 4, 133, "Channel 4 turns single notes into chords with effect J, so that 4 channels sound like many more."},
        {"jens-patrik.mod", "jens-patrik", "d-zire", 4, 98, "Channel 1 changes the speed on almost every row, between 10 and 7. That makes the rhythm swing."},
        {"the-circus.xm", "the circus", "unknown", 4, 154, "Made of only 9 sounds, and almost without effects.", DemoSong::NobodyKnows},
        {"64-amiga-song.xm", "64-amiga-song", "unknown", 4, 230, "Old game tunes with the sounds of the Commodore 64. On channel 1, effect D fades most notes out quickly.", DemoSong::NobodyKnows},
        {"my-own-0cc.xm", "my own 0cc", "rez and kenet", 6, 92, "Channel 5 plays the notes of channel 4 again, two rows later. That is an echo."},
        {"sleepy-sunflower.xm", "sleepy sunflower", "HyoChan", 9, 116, "Channel 2 is one long broken chord: effect J is on every row."},
        {"tears-of-october.xm", "Tears of october", "Gammis", 11, 171, "Channel 6 has no notes. It only changes the speed, on every row, which makes the rhythm swing."},
        {"little-date.it", "Little Date", "Nobuyuki", 16, 117, "A new version of a song by the group Ribbon. The composer's own notes are below ours, on the Mixer page."},
        {"outrun-2000-rmx.xm", "Outrun 2000 rmx", "Reptile and Sky", 18, 184, "A remix of the music of a racing game. Read the names of its instruments from top to bottom: they are a letter to you."},
        {"get-a-brian-morans.xm", "Get A Brian Morans", "FearofDark", 21, 262, "A long song that keeps changing: every pattern is played only once."},
        {"marmelade-dream.it", "marmelade dream", "skybax", 36, 288, "The longest song in this list, with the most channels. Channels 1 to 3 build chords together, one note each."},
    };
    return list;
}

QString DemoSong::credit() const
{
    return QString("\"%1\" by %2").arg(title, rights == NobodyKnows ? "an unknown musician" : composer);
}

QString DemoSong::terms() const
{
    switch (rights) {
    case Ours: return {};
    case PublicDomain: return "This song is in the public domain, so you may use it in something of your own.";
    case NobodyKnows: return "We could not find out who made this song, but it still belongs to them. Learn from it, and do not use it, or parts of it, in something of your own.";
    case Composers: break;
    }
    return QString("This song belongs to %1. Learn from it, but ask before you use it, or parts of it, in something of your own.").arg(composer);
}

Song loadDemoSong(const DemoSong &info)
{
    if (info.rights == DemoSong::Ours) return makeDemoSong();
    static const bool once = (openResources(), true);
    Q_UNUSED(once);
    QFile f(QString(":/songs/%1").arg(info.file));
    const LoadResult r = f.open(QIODevice::ReadOnly) ? Files::loadSong(f.readAll()) : LoadResult();
    if (!r.song) qFatal("The built-in song %s is missing or damaged.", info.file);
    Song song = *r.song;
    // Tracker musicians often signed their songs in the names of the instruments.
    // Those stay, except where one repeats a title that we do not show.
    for (int i = 1; i <= int(song.instruments.size()); ++i)
        if (!song.title.trimmed().isEmpty() && song.title != info.title && song.instrument(i)->name.contains(song.title.trimmed()))
            song.editInstrument(i).name = info.title;
    song.title = info.title;
    const QString own = song.message.trimmed();
    song.message = QString("%1.\n\n%2\n\n%3").arg(info.credit(), info.about, info.terms());
    if (!own.isEmpty()) song.message += "\n\n" + own;
    return song;
}
