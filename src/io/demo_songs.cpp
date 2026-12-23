#include "demo_songs.h"

#include "../core/demo_song.h"
#include "files.h"

#include <QFile>

static void openResources() { Q_INIT_RESOURCE(songs); }

const std::vector<DemoSong> &demoSongs()
{
    static const std::vector<DemoSong> list = {
        {"lavender-fields", "Lavender Fields", "Lavender Tracker", 10, 71, "The best one to start with. Its notes, on the Mixer page, tell you what to look at.", DemoSong::Ours},
        {"dragon-atlas", "dragon atlas", "radix", 16, 147, "Channel 7 turns single notes into chords: its effect J jumps between three notes very quickly.", DemoSong::PublicDomain},
        {"knas", "knas", "zaiko of torment", 4, 92, "Shows how full a song can sound with only 4 channels."},
        {"black-squadron", "Black Squadron", "dalezy", 8, 31, "A short tune that goes round and round, made of tiny sounds."},
        {"caramel-condition", "caramel condition", "ko0x", 32, 181, "A long song with many layers. Scroll sideways to see all of its channels."},
        {"reloaded-keygen-1", "Reloaded Keygen #1", "LHS", 4, 51, "Easy to follow: 4 channels and only 5 patterns, each played twice."},
        {"unreeeal-superhero-3", "unreeeal superhero 3", "rez and kenet", 10, 128, "Some channels repeat another one three rows later. That is how trackers make an echo."},
    };
    return list;
}

QString DemoSong::terms() const
{
    switch (rights) {
    case Ours: return {};
    case PublicDomain: return "This song is in the public domain, so you may use it in something of your own.";
    case Composers: break;
    }
    return QString("This song belongs to %1. Learn from it, but ask before you use it, or parts of it, in something of your own.").arg(composer);
}

Song loadDemoSong(const DemoSong &info)
{
    if (info.rights == DemoSong::Ours) return makeDemoSong();
    static const bool once = (openResources(), true);
    Q_UNUSED(once);
    QFile f(QString(":/songs/%1.xm").arg(info.id));
    const LoadResult r = f.open(QIODevice::ReadOnly) ? Files::loadSong(f.readAll()) : LoadResult();
    if (!r.song) qFatal("The built-in song %s is missing or damaged.", info.id);
    Song song = *r.song;
    // Tracker musicians often signed their songs in the names of the instruments.
    // Those stay, except where one repeats a title that we do not show.
    for (int i = 1; i <= int(song.instruments.size()); ++i)
        if (!song.title.trimmed().isEmpty() && song.title != info.title && song.instrument(i)->name.contains(song.title.trimmed()))
            song.editInstrument(i).name = info.title;
    song.title = info.title;
    song.message = QString("\"%1\" by %2.\n\n%3\n\n%4").arg(info.title, info.composer, info.about, info.terms());
    return song;
}
