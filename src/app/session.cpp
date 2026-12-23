#include "session.h"

#include <QFileInfo>
#include <algorithm>

static constexpr size_t kUndoSteps = 500;
static constexpr int kMergeMs = 1500;

Session::Session(QObject *parent) : QObject(parent)
{
    m_song = std::make_shared<Song>(Song::makeEmpty());
    m_savedSong = m_song;
    m_sinceEdit.start();
}

// ----------------------------------------------------------------- song ---

void Session::publish(SongPtr song, unsigned changes)
{
    const bool was = isModified();
    m_song = std::move(song);
    if (!m_example) m_audio.with([&](Player &p) { p.setSong(m_song); });
    clampPlace();
    emit songChanged(changes);
    if (was != isModified()) emit modifiedChanged();
}

void Session::edit(const QString &what, unsigned changes, const std::function<void(Song &)> &change, const QString &mergeKey)
{
    auto next = std::make_shared<Song>(*m_song);
    change(*next);
    const bool merge = !mergeKey.isEmpty() && !m_undo.empty() && m_undo.back().mergeKey == mergeKey &&
                       m_sinceEdit.elapsed() < kMergeMs;
    if (!merge) {
        m_undo.push_back({m_song, what, mergeKey, changes, cursor()});
        if (m_undo.size() > kUndoSteps) m_undo.erase(m_undo.begin());
    }
    m_redo.clear();
    m_sinceEdit.restart();
    publish(next, changes);
    emit undoChanged();
}

void Session::tweak(unsigned changes, const std::function<void(Song &)> &change)
{
    auto next = std::make_shared<Song>(*m_song);
    change(*next);
    publish(next, changes);
}

void Session::step(std::vector<Step> &from, std::vector<Step> &to)
{
    if (from.empty()) return;
    const Step s = from.back();
    from.pop_back();
    to.push_back({m_song, s.what, {}, s.changes, s.place});
    auto next = std::make_shared<Song>(*s.song);
    // Mute buttons are not part of undo, so they stay as they are now.
    for (size_t i = 0; i < std::min(next->channels.size(), m_song->channels.size()); ++i)
        next->channels[i].muted = m_song->channels[i].muted;
    // Undoing back to the saved state should make the song "unmodified" again.
    const bool sameAsSaved = s.song == m_savedSong;
    publish(next, s.changes);
    if (sameAsSaved) { m_savedSong = m_song; emit modifiedChanged(); }
    // Show the user the place that has just changed.
    if ((s.changes & ChangedPatterns) && m_song->pattern(s.place.pattern)) {
        if (s.place.pattern != m_pattern) goToPattern(s.place.pattern);
        emit cursorRequested(s.place.row, s.place.channel);
    }
    emit undoChanged();
}

void Session::replaceSong(Song song, const QString &path)
{
    stop();
    m_undo.clear();
    m_redo.clear();
    m_order = m_row = m_channel = m_sample = 0;
    m_pattern = 0;
    m_song = std::make_shared<Song>(std::move(song));
    m_savedSong = m_song;
    m_path = path;
    m_audio.with([&](Player &p) { p.setSong(m_song); p.stop(); });
    for (size_t i = 0; i < m_song->orders.size(); ++i)
        if (m_song->pattern(m_song->orders[i])) { m_order = int(i); m_pattern = m_song->orders[i]; break; }
    m_instrument = m_song->instruments.empty() ? 0 : 1;
    clampPlace();
    emit songReplaced();
    emit songChanged(ChangedAll);
    emit undoChanged();
    emit modifiedChanged();
    emit placeChanged();
    emit instrumentChanged();
    emit cursorRequested(0, 0);
}

void Session::markSaved(const QString &path)
{
    m_path = path;
    m_savedSong = m_song;
    emit modifiedChanged();
}

void Session::markUnsaved()
{
    m_savedSong.reset();
    emit modifiedChanged();
}

QString Session::displayName() const
{
    if (!m_path.isEmpty()) return QFileInfo(m_path).fileName();
    return m_song->title.isEmpty() ? QStringLiteral("New song") : m_song->title;
}

// ---------------------------------------------------------------- place ---

void Session::clampPlace()
{
    const Song &s = *m_song;
    const int order = std::clamp(m_order, 0, std::max(0, int(s.orders.size()) - 1));
    const int pattern = std::clamp(m_pattern, 0, int(s.patterns.size()) - 1);
    const int instrument = std::clamp(m_instrument, s.instruments.empty() ? 0 : 1, int(s.instruments.size()));
    const bool moved = order != m_order || pattern != m_pattern;
    m_order = order;
    m_pattern = pattern;
    m_row = std::clamp(m_row, 0, s.patterns[size_t(m_pattern)]->rows() - 1);
    m_channel = std::clamp(m_channel, 0, s.numChannels() - 1);
    if (moved) emit placeChanged();
    if (instrument != m_instrument) { m_instrument = instrument; emit instrumentChanged(); }
    const Instrument *ins = s.instrument(m_instrument);
    const int sample = std::clamp(m_sample, 0, ins ? std::max(0, int(ins->samples.size()) - 1) : 0);
    if (sample != m_sample) { m_sample = sample; emit sampleChanged(); }
}

void Session::goToOrder(int order)
{
    if (order < 0 || order >= int(m_song->orders.size())) return;
    m_order = order;
    if (m_song->pattern(m_song->orders[size_t(order)])) m_pattern = m_song->orders[size_t(order)];
    clampPlace();
    emit placeChanged();
}

void Session::goToPattern(int pattern)
{
    if (!m_song->pattern(pattern)) return;
    m_pattern = pattern;
    // Move the order position too, if this pattern is somewhere in the order.
    if (m_order >= int(m_song->orders.size()) || m_song->orders[size_t(m_order)] != pattern) {
        const auto it = std::find(m_song->orders.begin(), m_song->orders.end(), uint8_t(pattern));
        if (it != m_song->orders.end()) m_order = int(it - m_song->orders.begin());
    }
    clampPlace();
    emit placeChanged();
}

void Session::setCursor(int row, int channel)
{
    if (row == m_row && channel == m_channel) return;
    m_row = row;
    m_channel = channel;
    emit cursorChanged();
}

void Session::setInstrument(int number)
{
    number = std::clamp(number, m_song->instruments.empty() ? 0 : 1, int(m_song->instruments.size()));
    if (number == m_instrument) return;
    m_instrument = number;
    m_sample = 0;
    emit instrumentChanged();
}

void Session::setSample(int index)
{
    m_sample = index;
    clampPlace();
    emit sampleChanged();
}

const Sample *Session::currentSample() const
{
    const Instrument *ins = m_song->instrument(m_instrument);
    return ins && m_sample < int(ins->samples.size()) ? &ins->samples[size_t(m_sample)] : nullptr;
}

void Session::setOctave(int o) { m_octave = std::clamp(o, 0, 8); emit settingsChanged(); }
void Session::setStep(int s) { m_step = std::clamp(s, 0, 32); emit settingsChanged(); }
void Session::setWriteMode(bool on) { m_write = on; emit settingsChanged(); }
void Session::setFollow(bool on) { m_follow = on; emit settingsChanged(); }

// -------------------------------------------------------------- playing ---

void Session::playSongFromStart()
{
    endExample();
    m_audio.with([](Player &p) { p.playSong(0, 0); });
    emit transportChanged();
}

void Session::playPattern()
{
    endExample();
    m_audio.with([&](Player &p) { p.playPattern(m_pattern, 0, m_order); });
    emit transportChanged();
}

void Session::playFromCursor()
{
    endExample();
    // If the open pattern is where the order says, continue into the song.
    const bool inSong = m_order < int(m_song->orders.size()) && m_song->orders[size_t(m_order)] == m_pattern;
    m_audio.with([&](Player &p) {
        if (inSong) p.playSong(m_order, m_row);
        else p.playPattern(m_pattern, m_row, m_order);
    });
    emit transportChanged();
}

void Session::playRow()
{
    endExample();
    m_audio.with([&](Player &p) { p.playRow(m_pattern, m_row, m_order); });
    emit transportChanged();
}

void Session::stop()
{
    endExample();
    m_audio.with([](Player &p) { p.stop(); });
    m_heldNotes.clear();
    emit transportChanged();
}

void Session::setRepeatSong(bool on)
{
    m_repeat = on;
    m_audio.with([&](Player &p) { p.setRepeatSong(on); });
    emit settingsChanged();
}

PlayPosition Session::position()
{
    PlayPosition pos = m_audio.with([](Player &p) { return p.position(); });
    if (m_example) pos.mode = PlayMode::Stopped;   // not a place in this song
    return pos;
}

void Session::playExample(const SongPtr &example, bool wholeSong)
{
    m_example = true;
    m_audio.with([&](Player &p) {
        p.stop();
        p.setSong(example);
        if (wholeSong) p.playSong();
        else p.playPattern(0, 0, 0, false);
    });
    emit transportChanged();
}

bool Session::isPlayingExample()
{
    return m_example && m_audio.with([](Player &p) { return p.isPlaying(); });
}

void Session::endExample()
{
    if (!m_example) return;
    m_example = false;
    m_audio.with([&](Player &p) { p.stop(); p.setSong(m_song); p.stop(); });
}

void Session::noteOn(int key, int note, int instrument, int sample)
{
    if (!isRealNote(note)) return;
    if (instrument < 0) instrument = m_instrument;
    m_audio.with([&](Player &p) { p.previewOn(key, instrument, note, -1, sample); });
    m_heldNotes[key] = note;
    emit notePlayed(note, true);
}

void Session::noteOff(int key)
{
    const auto it = m_heldNotes.find(key);
    if (it == m_heldNotes.end()) return;
    m_audio.with([&](Player &p) { p.previewOff(key); });
    const int note = it->second;
    m_heldNotes.erase(it);
    emit notePlayed(note, false);
}

void Session::allNotesOff()
{
    while (!m_heldNotes.empty()) noteOff(m_heldNotes.begin()->first);
}
