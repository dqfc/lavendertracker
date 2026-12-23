// Session: everything the windows share.
//
//   * the open song, with undo and redo
//   * where the user is (pattern, instrument, octave...)
//   * playing and trying out notes
//
// Views never change the song directly. They call edit() with a small function
// that does the change, which takes care of undo, of telling the audio engine
// and of refreshing every view.
#pragma once

#include "../core/song.h"
#include "../engine/audio.h"

#include <QElapsedTimer>
#include <QObject>
#include <functional>
#include <map>

// What an edit touched, so that views only refresh when they need to.
enum Change : unsigned {
    ChangedPatterns = 1, ChangedOrders = 2, ChangedInstruments = 4, ChangedSettings = 8, ChangedAll = 15
};

struct Place { int pattern = 0, row = 0, channel = 0; };

class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(QObject *parent = nullptr);

    AudioEngine &audio() { return m_audio; }

    // --- the song ---
    const Song &song() const { return *m_song; }
    SongPtr songPtr() const { return m_song; }
    // Edits with the same non-empty mergeKey, made shortly after each other,
    // become a single undo step (dragging a slider, typing two digits).
    void edit(const QString &what, unsigned changes, const std::function<void(Song &)> &change,
              const QString &mergeKey = {});
    // For things that should not clutter up undo, such as muting a channel.
    void tweak(unsigned changes, const std::function<void(Song &)> &change);
    void replaceSong(Song song, const QString &path);

    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    QString undoText() const { return m_undo.empty() ? QString() : m_undo.back().what; }
    QString redoText() const { return m_redo.empty() ? QString() : m_redo.back().what; }
    void undo() { step(m_undo, m_redo); }
    void redo() { step(m_redo, m_undo); }

    bool isModified() const { return m_song != m_savedSong; }
    void markSaved(const QString &path);
    void markUnsaved();                        // recovered songs, imports
    QString path() const { return m_path; }
    QString displayName() const;

    // --- where the user is ---
    int order() const { return m_order; }
    int pattern() const { return m_pattern; }
    void goToOrder(int order);
    void goToPattern(int pattern);             // leaves the order position alone
    Place cursor() const { return {m_pattern, m_row, m_channel}; }
    void setCursor(int row, int channel);
    int instrument() const { return m_instrument; }        // 1-based; 0 if none
    void setInstrument(int number);
    int sample() const { return m_sample; }                // index in instrument
    void setSample(int index);
    const Sample *currentSample() const;
    int octave() const { return m_octave; }
    void setOctave(int o);
    int step() const { return m_step; }
    void setStep(int s);
    bool writeMode() const { return m_write; }
    void setWriteMode(bool on);
    bool follow() const { return m_follow; }
    void setFollow(bool on);

    // --- playing ---
    void playSongFromStart();
    void playPattern();                        // the open one, round and round
    void playFromCursor();
    void playRow();
    void stop();
    void setRepeatSong(bool on);
    bool repeatSong() const { return m_repeat; }
    PlayPosition position();
    // Some windows borrow the player for a moment, to play an example of an
    // effect or a demo song, without touching the song you work on.
    void playExample(const SongPtr &example, bool wholeSong = false);
    bool isPlayingExample();
    void endExample();

    void noteOn(int key, int note, int instrument = -1, int sample = -1);
    void noteOff(int key);
    void allNotesOff();

signals:
    void songChanged(unsigned changes);
    void songReplaced();
    void undoChanged();
    void modifiedChanged();
    void placeChanged();                       // pattern or order position
    void cursorChanged();
    void cursorRequested(int row, int channel); // e.g. after undo
    void instrumentChanged();
    void sampleChanged();
    void settingsChanged();                    // octave, step, write, follow
    void transportChanged();
    void notePlayed(int note, bool on);        // for the on-screen piano

private:
    struct Step { SongPtr song; QString what, mergeKey; unsigned changes; Place place; };
    void step(std::vector<Step> &from, std::vector<Step> &to);
    void publish(SongPtr song, unsigned changes);
    void clampPlace();

    AudioEngine m_audio;
    SongPtr m_song, m_savedSong;
    QString m_path;
    std::vector<Step> m_undo, m_redo;
    QElapsedTimer m_sinceEdit;
    int m_order = 0, m_pattern = 0, m_row = 0, m_channel = 0;
    int m_instrument = 0, m_sample = 0, m_octave = 5, m_step = 1;
    bool m_write = true, m_follow = true, m_repeat = false, m_example = false;
    std::map<int, int> m_heldNotes;            // key -> note, for the piano
};
