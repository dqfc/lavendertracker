// The text and the checks of the guided tour. See tutorial.h for how it runs.
#include "commands.h"
#include "instrument_panel.h"
#include "main_window.h"
#include "order_strip.h"
#include "pattern_view.h"
#include "piano_widget.h"
#include "session.h"
#include "theme.h"
#include "tutorial.h"

#include <QDockWidget>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>

void MainWindow::startTour()
{
    m_session->stop();
    Song fresh = Song::makeEmpty(8, 16);       // one short bar, quickly filled
    fresh.title = "My first beat";
    m_session->replaceSong(std::move(fresh), {});
    m_session->setWriteMode(true);
    m_session->setOctave(5);
    m_session->setStep(1);
    showPage(m_patternPage);
    m_helperDock->show();
    m_instrumentDock->show();
    m_view->setCursor(0, 0, NoteField);
    buildTutorial();
    m_tutorial->start();
}

void MainWindow::buildTutorial()
{
    const Theme &t = Theme::current();
    const auto key = [this, &t](const char *id) { return span(t.accent, m_commands->keyText(id).toHtmlEscaped(), true); };
    const auto k = [&t](const QString &text) { return span(t.accent, text, true); };

    // --- where to look ---
    const auto rectOf = [this](QWidget *w) { return w->isVisible() ? QRect(w->mapTo(this, QPoint()), w->size()) : QRect(); };
    const auto cells = [this](int row0, int row1, int channel) {
        return [this, row0, row1, channel] {
            const QRect r = m_view->cellRect(row0, channel).united(m_view->cellRect(row1, channel)).intersected(m_view->viewport()->rect());
            if (r.isEmpty()) return QRect();       // scrolled out of view
            return QRect(m_view->viewport()->mapTo(this, r.topLeft()), r.size());
        };
    };
    const auto button = [this, rectOf](const char *id) {
        return [this, rectOf, id] { QWidget *w = m_bar->widgetForAction(m_commands->action(id)); return w ? rectOf(w) : QRect(); };
    };

    // --- what has been done ---
    const auto song = [this]() -> const Song & { return m_session->song(); };
    const auto sounds = [song] { int n = 0; for (const auto &i : song().instruments) n += i->hasSound(); return n; };
    const auto note = [song](int row, int channel) { const Pattern &p = *song().pattern(0); return row < p.rows() && channel < p.channels() && isRealNote(p.at(row, channel).note); };
    const auto count = [song](int channel, const std::function<bool(const Cell &)> &f) {
        int n = 0;
        for (const auto &p : song().patterns)
            for (int r = 0; r < p->rows(); ++r)
                for (int c = 0; c < p->channels(); ++c) n += (channel < 0 || c == channel) && f(p->at(r, c));
        return n;
    };
    const auto playing = [this] { return m_session->position().mode != PlayMode::Stopped; };
    const auto isNote = [](const Cell &c) { return isRealNote(c.note); };

    m_tutorial->setSteps({
        {"Welcome!",
         "<p>In the next few minutes you will build a beat, and see how a tracker works while you do.</p>"
         "<p>The big grid is a <b>pattern</b>. Time runs from <b>top to bottom</b>, one row after another. The columns side by side are <b>channels</b>. "
         "Each channel plays one sound at a time.</p><p>Click <b>Next</b> to begin.</p>",
         {}, [this, rectOf] { return rectOf(m_view); }},
        {"Add a drum",
         "<p>A song needs sounds. Click the outlined button and choose <b>From the sound library</b>.</p>"
         "<p>Click <b>Kick</b> to hear it, press <b>Add to my song</b>, and then <b>Done</b>.</p>",
         [sounds] { return sounds() >= 1; }, [this, rectOf] { return rectOf(m_instruments->addButton()); }},
        {"Your first note",
         "<p>The cursor is on row 0 of channel 1. If it is not, click there.</p><p>Now press " + k("Z") + ".</p>"
         "<p>You should hear the kick, and see " + span(t.note, "C-5", true) + " (the note) and " + span(t.instrument, "01", true) + " (the instrument) in the grid. "
         "The keyboard works like a piano: the letters are the white and black keys.</p>",
         [note] { return note(0, 0); }, cells(0, 0, 0)},
        {"Set the step",
         "<p>The cursor moved down after the note. How far it moves is called the <b>step</b>.</p>"
         "<p>Four rows make one beat, so a step of 4 puts a drum on every beat. Press " + key("step-4") + ", or type 4 into the outlined box.</p>",
         [this] { return m_session->step() == 4; }, [this, rectOf] { return rectOf(m_step); }},
        {"Four on the floor",
         "<p>Go to row 4 with the arrow keys and press " + k("Z") + " three times. The cursor jumps along by itself.</p>"
         "<p>You want kicks on rows <b>0, 4, 8 and 12</b>. If one lands in the wrong place, press " + key("undo") + " to undo it.</p>",
         [note] { return note(0, 0) && note(4, 0) && note(8, 0) && note(12, 0); }, cells(0, 15, 0)},
        {"Listen",
         "<p>Press " + key("play-pattern") + " to play the pattern. It starts again when it reaches the end.</p>",
         playing, button("play-pattern")},
        {"And stop",
         "<p>That is a beat! Press " + key("play-pattern") + " again to stop.</p>",
         [playing] { return !playing(); }, button("play-pattern")},
        {"A second drum",
         "<p>Add another sound in the same way: this time the <b>Snare</b>.</p>",
         [sounds] { return sounds() >= 2; }, [this, rectOf] { return rectOf(m_instruments->addButton()); }},
        {"The snare answers",
         "<p>Each channel plays one sound at a time, so the snare gets its own channel. Press " + key("channel-right") + " to go to channel 2.</p>"
         "<p>Put a snare on rows <b>4</b> and <b>12</b> with " + k("Z") + ".</p><p>The new sound is already selected in the list on the left. The selected sound is the one you play.</p>",
         [note] { return note(4, 1) && note(12, 1); }, cells(0, 15, 1)},
        {"Many notes at once",
         "<p>Add the <b>Closed hi-hat</b>. Go to channel 3, row 0, and press " + k("Z") + " once.</p>"
         "<p>Then move back up to that note and press " + key("repeat-every") + ". Type <b>2</b> to copy it to every second row. No need to do everything by hand.</p>",
         [count, isNote] { return count(2, isNote) >= 6; }, cells(0, 15, 2)},
        {"Softer and louder",
         "<p>Even hi-hats sound like a machine. Every cell has a " + span(t.volume, "volume", true) + " column: from 00 (silent) to 64 (full).</p>"
         "<p>Go to row 2 of channel 3 and press " + key("right") + " until the cursor is on the two dots after the instrument number. Type " + span(t.volume, "30", true) + ".</p>"
         "<p>Do the same on a few other rows if you like.</p>",
         [count] { return count(-1, [](const Cell &c) { return c.volCmd == VolCmd::Volume; }) >= 1; }, cells(2, 2, 2)},
        {"Now a melody",
         "<p>Add a sound with a pitch, such as <b>Pluck bass</b> or <b>Electric piano</b>. Go to channel 4 and play some different keys.</p>"
         "<p>The piano at the bottom shows which key is which note. " + key("octave-down") + " and " + key("octave-up") + " make it lower or higher.</p>"
         "<p>Write at least three notes. Not sure which? " + k("Z") + ", " + k("C") + ", " + k("B") + " and " + k("M") + " sound good together in any order.</p>",
         [count, isNote] { return count(3, isNote) >= 3; }, [this, rectOf] { return rectOf(m_pianoDock->isVisible() ? static_cast<QWidget *>(m_pianoDock) : m_view); }},
        {"Add an effect",
         "<p>The last column is for " + span(t.effect, "effects", true) + ": slides, wobbles, echoes and more.</p>"
         "<p>Put the cursor on one of your melody notes and press " + key("choose-effect") + ". Try <b>Vibrato</b> or <b>Bend pitch down</b>, click <b>Listen</b>, then put it in the pattern.</p>",
         [count] { return count(-1, [](const Cell &c) { return c.effect != 0; }) >= 1; }, cells(0, 15, 3)},
        {"Ask about anything",
         "<p>Below this card, the <b>Helper</b> explains the cell under the cursor. Move over your notes and read along.</p>"
         "<p>It also explains whatever you point at with the mouse. Try some of the buttons at the top.</p>",
         {}, {}},
        {"More than one pattern",
         "<p>A song is made of several patterns, played one after another. The strip above the grid shows the order.</p>"
         "<p>Press " + key("pattern-copy") + " to make a copy of this pattern. Then change something in it: leave out some kicks, or play another melody.</p>",
         [song] { return song().orders.size() >= 2; }, [this, rectOf] { return rectOf(m_orders); }},
        {"Play the whole song",
         "<p>" + key("play-pattern") + " only repeats the pattern you are looking at. To hear all of them in order, press " + key("play-song") + ".</p>",
         [this] { return m_session->position().mode == PlayMode::Song; }, button("play-song")},
        {"Keep it",
         "<p>Press " + key("save") + " to save your song. All its sounds are saved with it, in one file.</p>"
         "<p>To send it to a friend, use <b>File, Export as a sound file</b>.</p>",
         [this] { return !m_session->path().isEmpty() && !m_session->isModified(); }, button("save")},
        {"That's it!",
         "<p>You now know everything you need to make a song. What next?</p>"
         "<ul><li>Open the <b>demo song</b> from the File menu and look at how it is made. Below it are songs by other musicians.</li>"
         "<li>Press " + key("manual") + " for the manual. The page <b>Recipes</b> has ready-made ideas.</li>"
         "<li>Press " + key("find") + " and type what you want to do whenever you cannot find something.</li></ul>",
         {}, {}},
    });
}
