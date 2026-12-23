#include "main_window.h"

#include "../core/demo_song.h"
#include "../core/effects.h"
#include "../core/starter_sounds.h"
#include "../io/demo_songs.h"
#include "../io/files.h"
#include "commands.h"
#include "dialogs.h"
#include "effect_chooser.h"
#include "help.h"
#include "helper_panel.h"
#include "instrument_page.h"
#include "instrument_panel.h"
#include "manual.h"
#include "order_strip.h"
#include "pattern_view.h"
#include "piano_widget.h"
#include "session.h"
#include "song_page.h"
#include "sound_page.h"
#include "theme.h"
#include "tutorial.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QWhatsThis>
#include <cmath>

// ================================================================== meter ===

OutputMeter::OutputMeter(QWidget *parent) : QWidget(parent) { setFixedSize(84, 34); }

void OutputMeter::show(std::vector<float> wave, float left, float right)
{
    m_wave = std::move(wave);
    m_left = std::max(left, m_left * 0.86f);
    m_right = std::max(right, m_right * 0.86f);
    if (left > 0.985f || right > 0.985f) m_clip = 40;
    else if (m_clip > 0) --m_clip;
    update();
}

void OutputMeter::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(t.line, 1));
    p.setBrush(t.window);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
    const QRectF scope(6, 3, width() - 32, height() - 6);
    p.setPen(QPen(t.accent, 1.3));
    if (m_wave.size() > 1) {
        // Start at an upward crossing, so that the picture stands still.
        size_t start = 0;
        const size_t shown = m_wave.size() / 2;
        for (size_t i = 1; i < shown; ++i)
            if (m_wave[i - 1] < 0 && m_wave[i] >= 0) { start = i; break; }
        QPolygonF line;
        for (int x = 0; x <= int(scope.width()); ++x) {
            const float v = m_wave[std::min(start + size_t(x * double(shown) / scope.width()), m_wave.size() - 1)];
            line << QPointF(scope.x() + x, scope.center().y() - std::clamp(v, -1.0f, 1.0f) * scope.height() * 0.5);
        }
        p.drawPolyline(line);
    }
    int x = width() - 20;
    for (float level : {m_left, m_right}) {
        const QRectF bar(x, 4, 6, height() - 8);
        p.fillRect(bar, t.line);
        const double h = bar.height() * std::min(1.0, std::sqrt(double(level)));
        p.fillRect(QRectF(bar.x(), bar.bottom() - h, bar.width(), h), m_clip ? t.bad : level > 0.8f ? t.warn : t.good);
        x += 8;
    }
}

// ================================================================= window ===

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), m_session(new Session(this)), m_commands(new Commands(this))
{
    setObjectName("MainWindow");
    setWindowIcon(appIcon());
    setAcceptDrops(true);
    setDockOptions(AnimatedDocks | AllowTabbedDocks);
    Help::instance()->setCommands(m_commands);

    m_pages = new QTabWidget(this);
    m_pages->setDocumentMode(true);
    m_pages->tabBar()->setFocusPolicy(Qt::NoFocus);
    m_patternPage = new QWidget(m_pages);
    auto *pageLayout = new QVBoxLayout(m_patternPage);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    m_orders = new OrderStrip(m_session, m_patternPage);
    m_view = new PatternView(m_session, m_commands, m_patternPage);
    pageLayout->addWidget(m_orders);
    pageLayout->addWidget(m_view, 1);
    m_sound = new SoundPage(m_session, m_pages);
    m_instrumentPage = new InstrumentPage(m_session, m_pages);
    m_songPage = new SongPage(m_session, m_pages);
    m_pages->addTab(m_patternPage, makeIcon("pattern", false), "Pattern");
    m_pages->addTab(m_sound, makeIcon("wave", false), "Sound");
    m_pages->addTab(m_instrumentPage, makeIcon("envelope", false), "Instrument");
    m_pages->addTab(m_songPage, makeIcon("mixer", false), "Mixer");
    for (QWidget *w : std::initializer_list<QWidget *>{m_sound, m_instrumentPage, m_songPage}) w->setFocusPolicy(Qt::ClickFocus);
    setCentralWidget(m_pages);
    Help::describe(m_view, "Pattern", "The grid where you write the music. Time runs from top to bottom, and each channel plays one note at a time.", {}, "patterns");
    Help::describe(m_orders, "Song order", "The patterns, in the order in which they are played. Click a block to edit it, drag to move it, right-click for more.", {}, "order");
    Help::describe(m_pages->tabBar(), "Pages", "Pattern: write notes. Sound: edit recordings. Instrument: shape how a sound behaves. Mixer: balance the channels and set the tempo.", {}, "window");

    m_commands->setScopeWidget(Scope::Pattern, m_view);
    m_commands->setScopeWidget(Scope::Sound, m_sound);
    // The instrument panel is needed by some commands.
    m_instruments = new InstrumentPanel(m_session, this);
    defineCommands();

    const auto dock = [this](const QString &title, const char *name, QWidget *w, Qt::DockWidgetArea area) {
        auto *d = new QDockWidget(title, this);
        d->setObjectName(name);
        d->setWidget(w);
        d->setFeatures(QDockWidget::DockWidgetMovable);   // hidden with the View menu instead
        addDockWidget(area, d);
        return d;
    };
    m_instrumentDock = dock("Instruments", "InstrumentDock", m_instruments, Qt::LeftDockWidgetArea);
    m_helper = new HelperPanel(m_session, m_commands, m_view, this);
    m_helperDock = dock("Helper", "HelperDock", m_helper, Qt::RightDockWidgetArea);
    m_piano = new PianoPanel(m_session, this);
    m_pianoDock = dock("Piano", "PianoDock", m_piano, Qt::BottomDockWidgetArea);
    Help::describe(m_instrumentDock, "Instruments", "The sounds of this song. The selected one is used for the notes you type.", {}, "instruments");
    Help::describe(m_helperDock, "Helper", "Explains the cell under the cursor and whatever you point at with the mouse.", "panel-helper", "window");
    Help::describe(m_pianoDock, "Piano", "Shows which computer key plays which note. You can also click it with the mouse.", "panel-piano", "patterns");
    resizeDocks({m_instrumentDock, m_helperDock}, {230, 280}, Qt::Horizontal);

    m_tutorial = new Tutorial(this, m_helper);
    m_helper->setTopCard(m_tutorial);
    buildToolBar();
    buildMenus();


    m_message = new QLabel(this);
    m_message->setTextFormat(Qt::PlainText);
    m_where = new QLabel(this);
    m_where->setProperty("dim", true);
    statusBar()->addWidget(m_message, 1);
    statusBar()->addPermanentWidget(m_where);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setContentsMargins(8, 0, 8, 0);
    Help::describe(statusBar(), "Messages", "Tells you what just happened, or why something could not be done.", {}, "window");

    // --- wiring ---
    for (auto *w : std::initializer_list<QWidget *>{m_view, m_orders, m_instruments, m_sound, m_instrumentPage, m_songPage})
        connect(w, SIGNAL(message(QString)), this, SLOT(showMessage(QString)));
    connect(m_view, &PatternView::chooserRequested, this, [this] { chooseEffect(); });
    connect(m_view, &PatternView::menuRequested, this, [this](const QPoint &p) {
        QMenu menu(this);
        for (const char *id : {"choose-effect", "chord", "", "cut", "copy", "paste", "paste-gaps", "duplicate", "", "nudge-up", "nudge-down", "interpolate", "humanize", "scale-volumes", "apply-instrument", "", "repeat-every", "echo", "stretch", "squeeze", "", "insert-row", "remove-row"}) {
            if (*id) menu.addAction(m_commands->action(id));
            else menu.addSeparator();
        }
        menu.exec(p);
    });
    connect(m_view, &PatternView::userMoved, this, [this] {
        if (m_followPaused || m_session->position().mode == PlayMode::Stopped) return;
        m_followPaused = true;
        say(QString("The view has stopped following the music, so that you can look around. Press %1 to follow again.").arg(m_commands->keyText("follow")));
    });
    connect(m_view, &PatternView::renameChannelRequested, this, [this](int c) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Channel name", QString("Name for channel %1:").arg(c + 1), QLineEdit::Normal, m_session->song().channels[size_t(c)].name, &ok);
        if (ok) m_session->edit("Rename channel", ChangedSettings, [&](Song &s) { s.channels[size_t(c)].name = name.trimmed(); });
    });
    connect(m_instruments, &InstrumentPanel::openSoundPage, this, [this] { showPage(m_sound); });
    // After picking an instrument, the next key press should write a note.
    connect(m_instruments->list(), &QListWidget::itemClicked, this, [this] { if (m_pages->currentWidget() == m_patternPage) m_view->setFocus(); });
    connect(m_session, &Session::placeChanged, this, [this] { if (m_pages->currentWidget() == m_patternPage && !m_view->hasFocus() && m_orders->underMouse()) m_view->setFocus(); });
    connect(m_pages, &QTabWidget::currentChanged, this, [this] {
        QWidget *w = m_pages->currentWidget();
        (w == m_patternPage ? static_cast<QWidget *>(m_view) : w)->setFocus();
        m_helper->setPatternVisible(w == m_patternPage);
    });
    connect(m_helper, &HelperPanel::manualRequested, this, &MainWindow::openManual);
    connect(m_helper, &HelperPanel::chooseEffectRequested, this, [this] { chooseEffect(); });
    connect(m_session, &Session::undoChanged, this, &MainWindow::updateActions);
    connect(m_session, &Session::settingsChanged, this, &MainWindow::updateActions);
    connect(m_session, &Session::songChanged, this, &MainWindow::updateActions);
    connect(m_session, &Session::modifiedChanged, this, &MainWindow::updateTitle);
    connect(m_session, &Session::songReplaced, this, &MainWindow::updateTitle);
    connect(m_session, &Session::transportChanged, this, [this] { m_followPaused = false; m_followOrder = -1; });
    connect(m_tutorial, &Tutorial::finished, this, [this] { m_view->setFocus(); });
    connect(m_tutorial, &Tutorial::stepShown, m_helper, &HelperPanel::scrollToTop);
    qApp->installEventFilter(this);

    m_commands->loadKeys();
    connect(m_commands, &Commands::keysChanged, this, &MainWindow::updateMenuTitles);
    updateMenuTitles();
    updateActions();
    updateTitle();

    QSettings settings;
    resize(QSize(1360, 860).boundedTo(QGuiApplication::primaryScreen()->availableSize() - QSize(20, 50)));
    if (settings.contains("window/geometry")) restoreGeometry(settings.value("window/geometry").toByteArray());
    if (settings.contains("window/state")) restoreState(settings.value("window/state").toByteArray(), 1);
    m_volume->setValue(settings.value("monitorVolume", 80).toInt());
    m_view->setFocus();

    auto *timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    connect(timer, &QTimer::timeout, this, &MainWindow::tick);
    timer->start(25);
    m_sinceTick.start();
    auto *saver = new QTimer(this);
    connect(saver, &QTimer::timeout, this, &MainWindow::autosave);
    saver->start(60 * 1000);
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    if (m_autosaving.valid()) m_autosaving.wait();
}

void MainWindow::showMessage(const QString &text) { say(text); }

void MainWindow::say(const QString &text)
{
    m_message->setText(text);
    m_messageAge.start();
}

// =============================================================== commands ===

void MainWindow::defineCommands()
{
    Commands &c = *m_commands;
    Session *s = m_session;
    PatternView *v = m_view;
    OrderStrip *o = m_orders;
    const auto P = Scope::Pattern;
    const auto N = Scope::NoteColumn;

    // --- Playing: everything is on the space bar ---
    QString g = "Playing";
    c.add("play-pattern", g, "Play this pattern", "Plays the pattern you are working on, round and round. Press it again to stop.", "Space", "F6", [this] { playOrStop(); }, Scope::Everywhere, "play-pattern");
    c.add("play-song", g, "Play the whole song", "Plays all patterns in the song order, from the very beginning.", "Ctrl+Space", "F5", [s] { s->playSongFromStart(); }, Scope::Everywhere, "play-song");
    c.add("play-cursor", g, "Play from here", "Plays the song from the row the cursor is on.", "Shift+Space", "F7", [s] { s->playFromCursor(); }, Scope::Everywhere, "play-cursor");
    c.add("stop", g, "Stop", "Stops the music and silences every note.", "F8", "=", [s] { s->stop(); }, Scope::Everywhere, "stop");
    c.add("play-row", g, "Hear this row", "Plays only the row under the cursor and steps to the next one. Good for listening closely.", "Ctrl+Enter; Ctrl+Return", "=", [s, v] { s->playRow(); v->moveRows(1); }, P);
    c.add("follow", g, "Follow the music", "Scrolls the pattern along while playing. When this is off you can edit one place while another plays.", "Ctrl+L", "Ctrl+F; Scroll Lock", [this] {
        if (m_followPaused && m_session->follow()) { m_followPaused = false; m_followOrder = -1; }
        else m_session->setFollow(!m_session->follow());
        updateActions();
    }, Scope::Everywhere, "follow")->setCheckable(true);
    c.add("repeat-song", g, "Repeat the song", "Starts the song again when it reaches the end.", "", "", [s] { s->setRepeatSong(!s->repeatSong()); }, Scope::Everywhere, "repeat")->setCheckable(true);
    c.add("mute", g, "Mute this channel", "Silences the channel the cursor is in, or lets it be heard again.", "Ctrl+M", "Alt+F9", [s] {
        s->tweak(ChangedSettings, [s](Song &x) { auto &m = x.channels[size_t(s->cursor().channel)].muted; m = !m; });
    });
    c.add("solo", g, "Hear only this channel", "Mutes all other channels. Use it again to bring them back.", "Ctrl+Shift+M", "Alt+F10", [s] {
        s->tweak(ChangedSettings, [s](Song &x) {
            const int me = s->cursor().channel;
            bool solo = !x.channels[size_t(me)].muted;
            for (int i = 0; i < x.numChannels(); ++i) if (i != me && !x.channels[size_t(i)].muted) solo = false;
            for (int i = 0; i < x.numChannels(); ++i) x.channels[size_t(i)].muted = !solo && i != me;
        });
    });
    c.add("unmute-all", g, "Unmute all channels", "Lets every channel be heard again.", "Ctrl+Alt+M", "=", [s] { s->tweak(ChangedSettings, [](Song &x) { for (auto &ch : x.channels) ch.muted = false; }); });

    // --- File ---
    g = "Song files";
    c.add("new", g, "New song", "Starts an empty song.", "Ctrl+N", "=", [this] { newSong(); }, Scope::Everywhere, "new");
    c.add("open", g, "Open...", "Opens a song: Lavender (.lavender), Impulse Tracker (.it), FastTracker (.xm), Scream Tracker (.s3m) or ProTracker (.mod).", "Ctrl+O", "F9; Ctrl+O", [this] { open(); }, Scope::Everywhere, "open");
    c.add("save", g, "Save", "Saves the song, including all its sounds, in one file.", "Ctrl+S", "=", [this] { save(); }, Scope::Everywhere, "save");
    c.add("save-as", g, "Save as...", "Saves the song under a new name.", "Ctrl+Shift+S", "F10; Ctrl+Shift+S", [this] { saveAs(); });
    c.add("export-wav", g, "Export as a sound file...", "Turns the song into a WAV file that anyone can listen to.", "Ctrl+Shift+E", "=", [this] { ExportDialog(m_session, this).exec(); });
    c.add("export-it", g, "Save a copy for other trackers...", "Writes an Impulse Tracker (.it) file, which OpenMPT, Schism Tracker and many others can open.", "", "", [this] { exportIt(); });
    c.add("demo", g, "Open the demo song", "A finished song to listen to, take apart and learn from.", "", "", [this] { if (maybeSave()) openDemo(); });
    for (const DemoSong &d : demoSongs())
        c.add(QString("demo-%1").arg(d.id), g, QString("Open \"%1\" by %2").arg(d.title, d.composer),
              QString("%1 %2 channels, %3:%4 long.").arg(d.about).arg(d.channels).arg(d.seconds / 60).arg(d.seconds % 60, 2, 10, QChar('0')),
              "", "", [this, d] { if (maybeSave()) openDemo(d); });
    c.add("quit", g, "Quit", "Closes the program. You are asked first if there is anything unsaved.", "Ctrl+Q", "=", [this] { close(); });

    // --- Edit ---
    g = "Editing";
    c.add("undo", g, "Undo", "Takes back your last change. You can go back hundreds of steps.", "Ctrl+Z", "Ctrl+Backspace; Ctrl+Z", [s] { s->undo(); }, Scope::Everywhere, "undo");
    c.add("redo", g, "Redo", "Brings back what you just undid.", "Ctrl+Shift+Z; Ctrl+Y", "=", [s] { s->redo(); }, Scope::Everywhere, "redo");
    c.add("cut", g, "Cut", "Copies the selection and empties it.", "Ctrl+X", "Alt+Z; Ctrl+X", [v] { v->cut(); }, P);
    c.add("copy", g, "Copy", "Copies the selection, or the cell under the cursor. Can also be pasted into OpenMPT.", "Ctrl+C", "Alt+C; Ctrl+C", [v] { v->copy(); }, P);
    c.add("paste", g, "Paste", "Puts the copied notes at the cursor, replacing what is there.", "Ctrl+V", "Alt+O; Ctrl+V", [v] { v->paste(false); }, P);
    c.add("paste-gaps", g, "Paste into empty cells only", "Like Paste, but leaves everything that is already there alone.", "Ctrl+Shift+V", "Alt+M; Ctrl+Shift+V", [v] { v->paste(true); }, P);
    c.add("select-all", g, "Select all", "Selects the whole channel. Press it again for the whole pattern.", "Ctrl+A", "Alt+L; Ctrl+A", [v] { v->selectAll(); }, P);
    c.add("duplicate", g, "Repeat selection below", "Copies the selected rows once more, right underneath.", "Ctrl+D", "=", [v] { v->duplicateSelection(); }, P);
    c.add("clear", g, "Clear", "Empties the part of the cell under the cursor, or everything selected, and steps down.", "Delete", ".", [v] { v->clearCells(); }, P);
    c.add("erase-back", g, "Step back and clear", "Goes back to the note you just typed and removes it, like in a text editor.", "Backspace", "=", [v] { v->eraseBack(); }, P);
    c.add("insert-row", g, "Insert a row", "Pushes the rest of this channel down by one row.", "Insert", "=", [v] { v->insertRow(false); }, P);
    c.add("insert-row-all", g, "Insert a row in all channels", "Pushes the rest of the pattern down by one row.", "Shift+Insert", "Alt+Insert", [v] { v->insertRow(true); }, P);
    c.add("remove-row", g, "Remove a row", "Takes this row out and pulls the rest of the channel up.", "Ctrl+Backspace", "Delete", [v] { v->removeRow(false); }, P);
    c.add("remove-row-all", g, "Remove a row in all channels", "Takes this row out and pulls the rest of the pattern up.", "Ctrl+Shift+Backspace", "Alt+Delete", [v] { v->removeRow(true); }, P);
    c.add("escape", g, "Let go", "Unselects, and stops notes that keep ringing.", "Escape", "=", [this] { m_view->clearSelection(); m_session->allNotesOff(); if (!m_wasPlaying) m_session->stop(); }, P);

    // --- Notes and values ---
    g = "Notes and values";
    c.add("write-mode", g, "Write mode", "On: what you play is written into the pattern. Off: practice mode, you can play freely without changing anything.", "Ctrl+E", "=", [this, s] {
        s->setWriteMode(!s->writeMode());
        say(s->writeMode() ? "Write mode: the notes you play are written into the pattern." : "Practice mode: play as you like, nothing is written.");
    }, Scope::Everywhere, "write")->setCheckable(true);
    c.add("note-off", g, "Note off", "Lets go of the key: the note stops, or fades out if the instrument is made that way. Shown as ===.", "1", "`", [v] { v->insertSpecialNote(kNoteOff); }, N);
    c.add("note-cut", g, "Note cut", "Silences the note at once. Shown as ^^^.", "Shift+1", "1", [v] { v->insertSpecialNote(kNoteCut); }, N);
    c.add("note-fade", g, "Note fade", "Lets the note fade away at the speed set on the Instrument page. Shown as ~~~.", "", "Shift+`", [v] { v->insertSpecialNote(kNoteFade); }, N);
    c.add("choose-effect", g, "Choose an effect...", "Opens a list of all effects, with explanations and sliders.", "Enter; Return", "=", [this] { chooseEffect(); }, P);
    c.add("nudge-up", g, "Raise a little", "Raises what is under the cursor or selected: notes by one semitone, numbers by one.", "Alt+Up", "Alt+Q; Alt+Up", [v] { v->nudge(1, false); }, P);
    c.add("nudge-down", g, "Lower a little", "Lowers notes by one semitone, numbers by one.", "Alt+Down", "Alt+A; Alt+Down", [v] { v->nudge(-1, false); }, P);
    c.add("nudge-up-big", g, "Raise a lot", "Raises notes by a whole octave, numbers by a larger step.", "Alt+PgUp", "Alt+Shift+Q; Alt+PgUp", [v] { v->nudge(1, true); }, P);
    c.add("nudge-down-big", g, "Lower a lot", "Lowers notes by a whole octave, numbers by a larger step.", "Alt+PgDown", "Alt+Shift+A; Alt+PgDown", [v] { v->nudge(-1, true); }, P);
    c.add("interpolate", g, "Fill in between", "Fills the selected rows with a smooth change from the first value to the last. Works on volumes and effects.", "Ctrl+I", "Alt+K; Alt+X; Ctrl+I", [v] { v->interpolate(); }, P);
    c.add("humanize", g, "Humanize volumes", "Makes the selected notes slightly uneven in volume, as if a person had played them.", "Ctrl+R", "=", [v] { v->humanize(); }, P);
    c.add("scale-volumes", g, "Make louder or quieter...", "Changes all volumes in the selection by a percentage.", "", "Alt+J", [this] { askScaleVolumes(); }, P);
    c.add("apply-instrument", g, "Use the current instrument", "Changes the selected notes to the instrument chosen in the list.", "Ctrl+Shift+I", "Alt+S; Ctrl+Shift+I", [v] { v->applyInstrument(); }, P);
    c.add("chord", g, "Insert a chord...", "Builds a chord from its name, such as minor or major.", "Ctrl+K", "=", [this] { ChordDialog(m_session, m_view, this).exec(); }, P);
    c.add("repeat-every", g, "Repeat down the pattern...", "Copies the cell under the cursor to every 2nd, 4th or 8th row. Handy for drums.", "Ctrl+Shift+R", "=", [this] { askRepeat(); }, P);
    c.add("echo", g, "Add an echo...", "Copies this channel's notes to the next channel, later and quieter.", "", "", [this] { EchoDialog d(this); if (d.exec()) m_view->addEcho(d.rows(), d.percent()); }, P);
    c.add("stretch", g, "Half speed", "Spreads the selection out to twice as many rows.", "", "Alt+F", [v] { v->stretch(true); }, P);
    c.add("squeeze", g, "Double speed", "Squeezes the selection into half as many rows.", "", "Alt+G", [v] { v->stretch(false); }, P);
    c.add("octave-down", g, "Octave down", "Makes the piano keys play lower notes.", "[; Ctrl+Shift+Down", "Num+/; [", [s] { s->setOctave(s->octave() - 1); });
    c.add("octave-up", g, "Octave up", "Makes the piano keys play higher notes.", "]; Ctrl+Shift+Up", "Num+*; ]", [s] { s->setOctave(s->octave() + 1); });
    for (int i = 0; i <= 9; ++i)
        c.add(QString("step-%1").arg(i), g, i == 0 ? QString("Step 0: stay on the row") : i == 1 ? QString("Step 1: go down 1 row") : QString("Step %1: go down %1 rows").arg(i),
              i == 0 ? QString("The cursor stays where it is after typing a note.") : QString("After typing a note, the cursor moves down %1 row%2.").arg(i).arg(i == 1 ? "" : "s"), QString("Alt+%1").arg(i), "=", [s, i] { s->setStep(i); });

    // --- Moving about ---
    g = "Moving around the pattern";
    struct Move { const char *id, *name, *help, *modern, *classic; std::function<void()> run; };
    const auto bar = [s] { return s->song().rowsPerBar; };
    const auto last = [s] { return s->song().pattern(s->pattern())->rows() - 1; };
    const std::vector<Move> moves = {
        {"up", "Up", "One row up.", "Up", "=", [v] { v->moveRows(-1); }},
        {"down", "Down", "One row down.", "Down", "=", [v] { v->moveRows(1); }},
        {"left", "Left", "To the previous column.", "Left", "=", [v] { v->moveFields(-1); }},
        {"right", "Right", "To the next column.", "Right", "=", [v] { v->moveFields(1); }},
        {"channel-left", "Previous channel", "To the same column of the channel on the left.", "Shift+Tab; Ctrl+Left", "Shift+Tab; Alt+Left; Ctrl+Left", [v] { v->moveChannels(-1); }},
        {"channel-right", "Next channel", "To the same column of the channel on the right.", "Tab; Ctrl+Right", "Tab; Alt+Right; Ctrl+Right", [v] { v->moveChannels(1); }},
        {"bar-up", "Up one bar", "Jumps up by one bar.", "PgUp", "=", [v, bar] { v->moveRows(-bar()); }},
        {"bar-down", "Down one bar", "Jumps down by one bar.", "PgDown", "=", [v, bar] { v->moveRows(bar()); }},
        {"top", "First row", "To the top of the pattern.", "Home", "Home; Ctrl+PgUp", [v] { v->moveToRow(0); }},
        {"bottom", "Last row", "To the bottom of the pattern.", "End", "End; Ctrl+PgDown", [v, last] { v->moveToRow(last()); }},
        {"select-up", "Select upwards", "Makes the selection one row larger or smaller.", "Shift+Up", "=", [v] { v->moveRows(-1, true); }},
        {"select-down", "Select downwards", "Makes the selection one row larger or smaller.", "Shift+Down", "=", [v] { v->moveRows(1, true); }},
        {"select-left", "Select to the left", "Makes the selection one column larger or smaller.", "Shift+Left", "=", [v] { v->moveFields(-1, true); }},
        {"select-right", "Select to the right", "Makes the selection one column larger or smaller.", "Shift+Right", "=", [v] { v->moveFields(1, true); }},
        {"select-bar-up", "Select up one bar", "Extends the selection by a whole bar.", "Shift+PgUp", "=", [v, bar] { v->moveRows(-bar(), true); }},
        {"select-bar-down", "Select down one bar", "Extends the selection by a whole bar.", "Shift+PgDown", "=", [v, bar] { v->moveRows(bar(), true); }},
        {"select-top", "Select to the first row", "Selects from here to the top.", "Shift+Home", "=", [v] { v->moveToRow(0, true); }},
        {"select-bottom", "Select to the last row", "Selects from here to the bottom.", "Shift+End", "=", [v, last] { v->moveToRow(last(), true); }},
    };
    for (const Move &m : moves) c.add(m.id, g, m.name, m.help, m.modern, m.classic, m.run, P);

    // --- Song order ---
    g = "Patterns and song order";
    c.add("order-previous", g, "Previous pattern in the song", "Opens the pattern that is played before this one.", "Ctrl+PgUp", "Num+-", [s] { s->goToOrder(s->order() - 1); });
    c.add("order-next", g, "Next pattern in the song", "Opens the pattern that is played after this one.", "Ctrl+PgDown", "Num++", [s] { s->goToOrder(s->order() + 1); });
    c.add("pattern-new", g, "New pattern", "Adds an empty pattern after this one.", "Ctrl+Shift+N", "=", [o] { o->addNewPattern(); }, Scope::Everywhere, "add");
    c.add("pattern-copy", g, "Copy to a new pattern", "Adds a copy of this pattern after it. Change the copy a little to keep the song interesting.", "Ctrl+Shift+D", "=", [o] { o->duplicatePattern(); }, Scope::Everywhere, "duplicate");
    c.add("pattern-repeat", g, "Play this pattern once more", "Adds the same pattern again. Changes to it are heard in both places.", "", "", [o] { o->repeatPattern(); }, Scope::Everywhere, "repeat");
    c.add("pattern-remove", g, "Take out of the song", "Removes this block from the song order. The pattern itself is kept.", "", "", [o] { o->removeBlock(); }, Scope::Everywhere, "remove");
    c.add("pattern-rename", g, "Name this pattern...", "Gives the pattern a name, such as \"Chorus\".", "", "", [o] { o->renamePattern(); });
    c.add("pattern-length", g, "Pattern length...", "Changes how many rows the pattern has.", "", "Ctrl+F2", [o] { o->resizePattern(); });
    c.add("order-move-left", g, "Move earlier in the song", "Swaps this block with the one before it.", "", "", [o] { o->moveBlock(-1); }, Scope::Everywhere, "left");
    c.add("order-move-right", g, "Move later in the song", "Swaps this block with the one after it.", "", "", [o] { o->moveBlock(1); }, Scope::Everywhere, "right");

    // --- Instruments ---
    g = "Instruments";
    InstrumentPanel *ins = m_instruments;
    c.add("sound-library", g, "Add a built-in sound...", "Browse ready-made drums, basses, leads and more, and listen before you choose.", "Ctrl+Shift+A", "=", [ins] { ins->openLibrary(); }, Scope::Everywhere, "library");
    c.add("sound-load", g, "Load sound files...", "Adds WAV, MP3, FLAC or OGG files as new instruments.", "Ctrl+Shift+O", "=", [ins] { ins->loadFiles(); }, Scope::Everywhere, "open");
    c.add("sound-from-song", g, "Borrow from another song...", "Copies instruments out of another song file.", "", "", [ins] { ins->importFromSong(); });
    c.add("instrument-previous", g, "Previous instrument", "Selects the instrument above in the list.", "Ctrl+Up", "=", [s] { s->setInstrument(s->instrument() - 1); });
    c.add("instrument-next", g, "Next instrument", "Selects the instrument below in the list.", "Ctrl+Down", "=", [s] { s->setInstrument(s->instrument() + 1); });
    c.add("instrument-rename", g, "Rename instrument...", "Gives the selected instrument another name.", "", "", [ins] { ins->rename(); });
    c.add("instrument-copy", g, "Duplicate instrument", "Makes a copy to experiment with.", "", "", [ins] { ins->duplicate(); }, Scope::Everywhere, "duplicate");
    c.add("instrument-remove", g, "Remove instrument", "Takes the selected instrument out of the song.", "", "", [ins] { ins->remove(); }, Scope::Everywhere, "remove");

    // --- Sound page ---
    g = "Sound page";
    SoundPage *w = m_sound;
    c.add("sound-play", g, "Listen to the selection", "Plays the selected part of the sound.", "Enter; Return", "=", [w] { w->playSelection(); }, Scope::Sound, "play-song");
    c.add("sound-cut", g, "Cut sound", "Copies the selected part and takes it out.", "Ctrl+X", "=", [w] { w->cut(); }, Scope::Sound);
    c.add("sound-copy", g, "Copy sound", "Copies the selected part.", "Ctrl+C", "=", [w] { w->copy(); }, Scope::Sound);
    c.add("sound-paste", g, "Paste sound", "Inserts the copied part.", "Ctrl+V", "=", [w] { w->paste(); }, Scope::Sound);
    c.add("sound-delete", g, "Delete the selected part", "Takes the selected part out of the sound.", "Delete", "=", [w] { w->removeSelection(); }, Scope::Sound);
    c.add("sound-select-all", g, "Select the whole sound", "Selects everything.", "Ctrl+A", "=", [w] { w->selectAll(); }, Scope::Sound);

    // --- View and help ---
    g = "Window";
    c.add("page-pattern", g, "Pattern page", "Where you write notes.", "F2", "=", [this] { showPage(m_patternPage); }, Scope::Everywhere, "pattern");
    c.add("page-sound", g, "Sound page", "Look at and edit recordings.", "F3", "=", [this] { showPage(m_sound); }, Scope::Everywhere, "wave");
    c.add("page-instrument", g, "Instrument page", "Shape how a sound starts, holds and fades.", "F4", "=", [this] { showPage(m_instrumentPage); }, Scope::Everywhere, "envelope");
    c.add("page-mixer", g, "Mixer page", "Balance the channels, set the tempo, and write notes about the song.", "F5", "F12", [this] { showPage(m_songPage); }, Scope::Everywhere, "mixer");
    c.add("panel-instruments", g, "Instrument list", "Shows or hides the list of instruments.", "", "", [this] { m_instrumentDock->setVisible(!m_instrumentDock->isVisible()); })->setCheckable(true);
    c.add("panel-helper", g, "Helper panel", "Shows or hides the panel that explains things.", "Ctrl+H", "=", [this] { m_helperDock->setVisible(!m_helperDock->isVisible()); })->setCheckable(true);
    c.add("panel-piano", g, "Piano", "Shows or hides the on-screen piano.", "Ctrl+P", "=", [this] { m_pianoDock->setVisible(!m_pianoDock->isVisible()); })->setCheckable(true);
    c.add("zoom-in", g, "Larger pattern text", "Makes the pattern easier to read.", "Ctrl+=; Ctrl++", "=", [v] { v->zoom(1); });
    c.add("zoom-out", g, "Smaller pattern text", "Fits more of the pattern on the screen.", "Ctrl+-", "=", [v] { v->zoom(-1); });
    c.add("zoom-reset", g, "Normal pattern text", "Back to the normal size.", "Ctrl+0", "=", [v] { v->zoom(0); });
    c.add("fullscreen", g, "Full screen", "Uses the whole screen. Press it again to go back.", "F11", "Alt+Return", [this] { setWindowState(windowState() ^ Qt::WindowFullScreen); });
    c.add("preferences", g, "Preferences...", "Colours, sound output and other settings.", "Ctrl+,", "=", [this] {
        PreferencesDialog d(m_session, this);
        connect(&d, &PreferencesDialog::themeChanged, this, &MainWindow::setTheme);
        d.exec();
    });

    g = "Help";
    c.add("manual", g, "Manual", "Everything explained, with a search box.", "F1", "=", [this] { openManual("start"); }, Scope::Everywhere, "help");
    c.add("whats-this", g, "What is this?", "Click this, then click anything in the window to have it explained.", "Shift+F1", "=", [] { QWhatsThis::enterWhatsThisMode(); }, Scope::Everywhere, "help");
    c.add("find", g, "Find anything...", "Type what you want to do and get straight to the command, effect, sound or manual page.", "Ctrl+F", "Ctrl+Shift+F", [this] { find(); }, Scope::Everywhere, "search");
    c.add("tour", g, "Guided tour", "Builds a first beat with you, step by step.", "", "", [this] { if (maybeSave()) startTour(); });
    c.add("shortcut-list", g, "List of shortcuts", "Shows all keyboard shortcuts on one page.", "Ctrl+/", "=", [this] { openManual("shortcuts"); });
    c.add("shortcuts", g, "Change shortcuts...", "Give any command another key, or switch to the classic tracker keys.", "", "", [this] { ShortcutsDialog(m_commands, this).exec(); });
    c.add("effect-list", g, "List of effects", "The manual page that explains every effect.", "", "", [this] { openManual("effect-list"); });
    c.add("save-manual", g, "Save the manual as a web page...", "For reading on a phone or tablet, or for printing.", "", "", [this] { saveManual(); });
    c.add("about", g, "About Lavender Tracker", "The version, and thanks.", "", "", [this] {
        QStringList composers;
        for (const DemoSong &d : demoSongs()) composers << d.composer;
        QMessageBox::about(this, "About Lavender Tracker", QString("<h3>Lavender Tracker %1</h3><p>A music tracker for people who have never used one, and for those who have.</p>"
                           "<p>It follows in the footsteps of Impulse Tracker, Schism Tracker and OpenMPT. You may use all built-in sounds freely in your own music, also in music you sell.</p>"
                           "<p>The sounds called <i>real</i> are recordings that their makers gave to everyone: the VCSL and VSCO 2 collections by Versilian Studios, and Virtuosity Drums, played by Austin McMahon. All others, and the demo song, are made by the program itself.</p>"
                           "<p>The songs by other musicians in the File menu belong to their composers: %2.</p>"
                           "<p>Lavender Tracker is free software under the MIT licence, except for those songs.</p>").arg(QApplication::applicationVersion(), composers.join(", ")));
    });
}

void MainWindow::buildMenus()
{
    const auto fill = [this](QMenu *menu, std::initializer_list<const char *> ids) {
        for (const char *id : ids) {
            if (*id) menu->addAction(m_commands->action(id));
            else menu->addSeparator();
        }
    };
    const auto menu = [this](const QString &title) {
        QMenu *m = menuBar()->addMenu(title);
        m->setToolTipsVisible(true);
        m_menus.push_back({m, title});
        return m;
    };
    QMenu *file = menu("&File");
    fill(file, {"new", "open"});
    m_recent = file->addMenu("Open recent");
    connect(m_recent, &QMenu::aboutToShow, this, &MainWindow::fillRecent);
    fill(file, {"demo"});
    QMenu *songs = file->addMenu("Songs by other musicians");
    songs->setToolTipsVisible(true);
    for (const DemoSong &d : demoSongs()) songs->addAction(m_commands->action(QString("demo-%1").arg(d.id)));
    fill(file, {"", "save", "save-as", "", "export-wav", "export-it", "", "preferences", "", "quit"});
    fill(menu("&Edit"), {"undo", "redo", "", "cut", "copy", "paste", "paste-gaps", "duplicate", "select-all", "", "clear", "insert-row", "insert-row-all", "remove-row", "remove-row-all"});
    QMenu *notes = menu("&Notes");
    fill(notes, {"write-mode", "", "choose-effect", "chord", "repeat-every", "echo", "", "note-off", "note-cut", "note-fade", "",
                 "nudge-up", "nudge-down", "nudge-up-big", "nudge-down-big", "", "interpolate", "humanize", "scale-volumes", "apply-instrument", "stretch", "squeeze", "", "octave-down", "octave-up"});
    QMenu *step = notes->addMenu("Step after each note");
    step->setToolTipsVisible(true);
    for (int i = 0; i <= 9; ++i) step->addAction(m_commands->action(QString("step-%1").arg(i)));
    fill(menu("&Song"), {"pattern-new", "pattern-copy", "pattern-repeat", "pattern-remove", "", "pattern-rename", "pattern-length", "", "order-move-left", "order-move-right", "order-previous", "order-next"});
    fill(menu("&Instruments"), {"sound-library", "sound-load", "sound-from-song", "", "instrument-previous", "instrument-next", "instrument-rename", "instrument-copy", "instrument-remove", "",
                                "sound-play", "sound-cut", "sound-copy", "sound-paste", "sound-delete", "sound-select-all"});
    fill(menu("&Play"), {"play-pattern", "play-song", "play-cursor", "play-row", "stop", "", "follow", "repeat-song", "", "mute", "solo", "unmute-all"});
    QMenu *view = menu("&View");
    fill(view, {"page-pattern", "page-sound", "page-instrument", "page-mixer", "", "panel-instruments", "panel-helper", "panel-piano", "", "zoom-in", "zoom-out", "zoom-reset", "fullscreen"});
    connect(view, &QMenu::aboutToShow, this, [this] {
        m_commands->action("panel-instruments")->setChecked(m_instrumentDock->isVisible());
        m_commands->action("panel-helper")->setChecked(m_helperDock->isVisible());
        m_commands->action("panel-piano")->setChecked(m_pianoDock->isVisible());
    });
    fill(menu("&Help"), {"tour", "manual", "find", "whats-this", "", "shortcut-list", "shortcuts", "effect-list", "", "save-manual", "about"});
}

void MainWindow::updateMenuTitles()
{
    // Alt+letter opens a menu, unless the user's key set needs it elsewhere.
    for (const auto &m : m_menus) {
        QString title = m.second;
        const QChar letter = title[title.indexOf('&') + 1].toUpper();
        const QKeySequence key(QString("Alt+%1").arg(letter), QKeySequence::PortableText);
        for (const QString &id : m_commands->ids())
            if (m_commands->find(id)->keys.contains(key)) { title.remove('&'); break; }
        m.first->setTitle(title);
    }
}

void MainWindow::buildToolBar()
{
    m_bar = addToolBar("Main toolbar");
    m_bar->setObjectName("MainToolBar");
    m_bar->setMovable(false);
    m_bar->setIconSize({22, 22});
    m_bar->setContextMenuPolicy(Qt::PreventContextMenu);
    const auto button = [this](const char *id, bool withText = false, const QString &page = {}) {
        QAction *a = m_commands->action(id);
        m_bar->addAction(a);
        auto *b = qobject_cast<QToolButton *>(m_bar->widgetForAction(a));
        b->setFocusPolicy(Qt::NoFocus);
        if (withText) b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        QString name = m_commands->find(id)->name;
        if (name.endsWith("...")) name.chop(3);
        Help::describe(b, name, m_commands->find(id)->help, id, page);
        return b;
    };
    for (const char *id : {"new", "open", "save"}) button(id, false, "files");
    m_bar->addSeparator();
    for (const char *id : {"undo", "redo"}) button(id, false, "patterns");
    m_bar->addSeparator();
    m_commands->action("play-pattern")->setIconText("Pattern");
    m_commands->action("play-song")->setIconText("Song");
    m_commands->action("write-mode")->setIconText("Write");
    button("play-pattern", true, "window");
    button("play-song", true, "window");
    for (const char *id : {"play-cursor", "stop"}) button(id, false, "window");
    m_bar->addSeparator();
    button("write-mode", true, "patterns");
    button("follow", false, "window");
    m_bar->addSeparator();

    const auto number = [this](const QString &label, int min, int max) {
        auto *l = new QLabel(label, m_bar);
        l->setContentsMargins(6, 0, 3, 0);
        m_bar->addWidget(l);
        auto *s = new QSpinBox(m_bar);
        s->setRange(min, max);
        s->setFocusPolicy(Qt::ClickFocus);
        s->setKeyboardTracking(false);
        m_bar->addWidget(s);
        return s;
    };
    m_octave = number("Octave", 0, 8);
    m_step = number("Step", 0, 32);
    m_tempo = number("Tempo", 32, 255);
    Help::describe(m_octave, "Octave", "How high or low the piano keys play. Each octave is 12 notes. 5 is the middle.", "octave-up", "patterns");
    Help::describe(m_step, "Step", "How many rows the cursor moves down after you type a note. With 4, a drum lands on every beat.", "step-4", "patterns");
    Help::describe(m_tempo, "Tempo", "How fast the song plays. 60 to 90 is slow, 120 to 140 is typical dance music.", {}, "timing");
    connect(m_octave, QOverload<int>::of(&QSpinBox::valueChanged), m_session, &Session::setOctave);
    connect(m_step, QOverload<int>::of(&QSpinBox::valueChanged), m_session, &Session::setStep);
    connect(m_tempo, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) { m_session->edit("Tempo", ChangedSettings, [v](Song &s) { s.tempo = v; }, "Tempo"); });
    // Enter confirms and returns to the pattern.
    for (QSpinBox *s : {m_octave, m_step, m_tempo}) connect(s, &QSpinBox::editingFinished, this, [this, s] { if (s->hasFocus() && m_pages->currentWidget() == m_patternPage) m_view->setFocus(); });

    m_bar->addSeparator();
    button("find");
    button("manual");

    auto *space = new QWidget(m_bar);
    space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_bar->addWidget(space);
    m_meter = new OutputMeter(m_bar);
    m_bar->addWidget(m_meter);
    Help::describe(m_meter, "Output", "The sound wave you are hearing, and its loudness on the left and right. If the bars turn red it is too loud: lower Loudness on the Mixer page.", {}, "mixer");
    auto *icon = new QLabel(m_bar);
    icon->setPixmap(makeIcon("volume").pixmap(20, 20));
    m_volumeIcon = icon;
    icon->setContentsMargins(8, 0, 2, 0);
    m_bar->addWidget(icon);
    m_volume = new QSlider(Qt::Horizontal, m_bar);
    m_volume->setRange(0, 100);
    m_volume->setFixedWidth(68);
    m_volume->setFocusPolicy(Qt::NoFocus);
    m_bar->addWidget(m_volume);
    for (QWidget *x : std::initializer_list<QWidget *>{icon, m_volume}) Help::describe(x, "Listening volume", "Only changes how loud you hear it. It has no effect on the song or on exported files.", {}, "mixer");
    connect(m_volume, &QSlider::valueChanged, this, [this](int v) {
        m_session->audio().setMonitorVolume(float(v * v) / 10000.0f);
        QSettings().setValue("monitorVolume", v);
    });
}

void MainWindow::updateActions()
{
    const auto set = [this](const char *id, bool enabled) { m_commands->action(id)->setEnabled(enabled); };
    set("undo", m_session->canUndo());
    set("redo", m_session->canRedo());
    m_commands->action("undo")->setText(m_session->canUndo() ? "Undo: " + m_session->undoText() : QString("Undo"));
    m_commands->action("redo")->setText(m_session->canRedo() ? "Redo: " + m_session->redoText() : QString("Redo"));
    m_commands->action("write-mode")->setChecked(m_session->writeMode());
    m_commands->action("follow")->setChecked(m_session->follow());
    m_commands->action("repeat-song")->setChecked(m_session->repeatSong());
    const QSignalBlocker a(m_octave), b(m_step), c(m_tempo);
    m_octave->setValue(m_session->octave());
    m_step->setValue(m_session->step());
    m_tempo->setValue(m_session->song().tempo);
}

void MainWindow::updateTitle()
{
    setWindowTitle(m_session->displayName() + "[*] - Lavender Tracker");
    setWindowModified(m_session->isModified());
}

void MainWindow::showPage(QWidget *page)
{
    m_pages->setCurrentWidget(page);
    (page == m_patternPage ? static_cast<QWidget *>(m_view) : page)->setFocus();
}

void MainWindow::setTheme()
{
    Theme::apply(QSettings().value("darkTheme", true).toBool());
    m_volumeIcon->setPixmap(makeIcon("volume").pixmap(20, 20));
    // Texts with colours in them are made again.
    emit m_commands->keysChanged();
    emit m_session->songChanged(ChangedAll);
    for (QWidget *w : qApp->allWidgets()) w->update();
}

// ================================================================ playing ===

void MainWindow::playOrStop()
{
    // In the classic key set F6 always starts, as people are used to.
    if (m_session->position().mode != PlayMode::Stopped && !m_commands->isClassic()) m_session->stop();
    else m_session->playPattern();
}

void MainWindow::tick()
{
    const double seconds = m_sinceTick.restart() / 1000.0;
    AudioEngine &audio = m_session->audio();
    if (!audio.isOpen()) audio.pumpSilently(int(std::min(seconds, 0.25) * 48000));

    const PlayPosition pos = m_session->position();
    const bool playing = pos.mode != PlayMode::Stopped;
    if (playing != m_wasPlaying) {
        m_wasPlaying = playing;
        m_commands->action("play-pattern")->setIcon(makeIcon(playing && !m_commands->isClassic() ? "stop" : "play-pattern"));
    }
    const bool inSong = pos.mode == PlayMode::Song;
    m_orders->setPlayOrder(inSong ? pos.order : -1);
    const bool wantFollow = (inSong || pos.mode == PlayMode::Pattern) && m_session->follow();
    if (wantFollow && !m_followPaused && inSong) {
        // Somebody else changed the place: the user clicked another block.
        if (m_followOrder >= 0 && m_session->order() != m_followOrder) m_followPaused = true;
        else if (pos.order != m_session->order() || pos.pattern != m_session->pattern()) m_session->goToOrder(pos.order);
        m_followOrder = pos.order;
    }
    if (!playing) m_view->setPlayRow(-1);      // first, so that the cursor is shown again
    m_view->setFollowing(wantFollow && !m_followPaused);
    const bool here = playing && pos.pattern == m_session->pattern() && (!inSong || pos.order == m_session->order());
    m_view->setPlayRow(here ? pos.row : -1);

    const int channels = m_session->song().numChannels();
    m_levels.resize(size_t(channels));
    audio.with([&](Player &p) { for (int c = 0; c < channels; ++c) m_levels[size_t(c)] = std::max(p.takePeak(c), m_levels[size_t(c)] * 0.85f); });
    if (m_patternPage->isVisible()) m_view->setLevels(m_levels);
    if (m_songPage->isVisible()) m_songPage->setLevels(m_levels);
    if (m_sound->isVisible()) m_sound->tick();
    if (m_instrumentPage->isVisible()) m_instrumentPage->tick();
    float left = 0, right = 0;
    audio.takeMasterPeaks(left, right);
    m_meter->show(audio.recentOutput(2048), left, right);

    QString where;
    if (playing) {
        const double bpm = m_session->song().bpm(pos.speed, pos.tempo);
        where = QString("%1row %2  |  %3 BPM").arg(inSong ? QString("Block %1 of %2, ").arg(pos.order + 1).arg(m_session->song().orders.size()) : QString("Pattern %1, ").arg(pos.pattern)).arg(pos.row).arg(bpm, 0, 'f', bpm == std::floor(bpm) ? 0 : 1);
    } else {
        where = m_session->writeMode() ? "Ready" : "Practice mode";
    }
    if (!audio.isOpen()) where += "  |  no sound output (see Preferences)";
    if (m_where->text() != where) m_where->setText(where);
    if (m_messageAge.isValid() && m_messageAge.elapsed() > 9000) { m_message->clear(); m_messageAge.invalidate(); }
}

// ============================================================ small tasks ===

void MainWindow::chooseEffect(const QString &id)
{
    if (!m_session->writeMode()) { say(QString("Practice mode is on. Press %1 to write into the pattern again.").arg(m_commands->keyText("write-mode"))); return; }
    if (m_pages->currentWidget() != m_patternPage) showPage(m_patternPage);
    EffectChooser d(m_session, m_view, this);
    if (!id.isEmpty()) d.select(id);
    connect(&d, &EffectChooser::manualRequested, this, &MainWindow::openManual);
    d.exec();
    m_view->setFocus();
}

void MainWindow::askScaleVolumes()
{
    bool ok = false;
    const int percent = QInputDialog::getInt(this, "Make louder or quieter", "New volume, compared to now, in percent\n(50 = half as loud, 100 = no change):", 80, 1, 400, 5, &ok);
    if (ok) m_view->scaleVolumes(percent);
}

void MainWindow::askRepeat()
{
    bool ok = false;
    const int rows = QInputDialog::getInt(this, "Repeat down the pattern", "Copy the cell under the cursor to every how many rows?\n(4 = every beat, 2 = twice per beat)", 4, 1, 64, 1, &ok);
    if (ok) m_view->repeatEvery(rows);
}

void MainWindow::openManual(const QString &page)
{
    if (!m_manual) m_manual = new ManualWindow(m_commands, this);
    m_manual->openPage(page);
    m_manual->show();
    m_manual->raise();
    m_manual->activateWindow();
}

void MainWindow::saveManual()
{
    QString path = QFileDialog::getSaveFileName(this, "Save the manual", QDir::homePath() + "/Lavender Tracker manual.html", "Web page (*.html)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".html")) path += ".html";
    const QString error = Files::writeFile(path, Manual::standalone(*m_commands).toUtf8());
    if (error.isEmpty()) say("The manual was saved. Open it with any web browser.");
    else QMessageBox::warning(this, "Could not save", error);
}

void MainWindow::find()
{
    std::vector<FinderDialog::Entry> list;
    for (const QString &id : m_commands->ids()) {
        const Command *c = m_commands->find(id);
        QAction *a = c->action;
        if (id == "find" || !a->isEnabled()) continue;
        list.push_back({"Do", c->name, c->help, m_commands->keyText(id), [this, c, a] {
            if (c->scope == Scope::Pattern || c->scope == Scope::NoteColumn) showPage(m_patternPage);
            if (c->scope == Scope::Sound) showPage(m_sound);
            a->trigger();
        }});
    }
    for (const EffectInfo &e : effectCatalogue()) list.push_back({"Effect", e.name, e.summary + " " + e.tip, QString(QChar(e.letter)), [this, id = e.id] { chooseEffect(id); }});
    for (const StarterSound &s : starterSounds()) list.push_back({"Add sound", s.name, s.description, {}, [this, id = s.id] { m_instruments->addInstrument(makeStarterSound(id)); }});
    for (const ManualPage &p : Manual::pages()) list.push_back({"Read", p.title, "A page of the manual. " + Manual::plainText(p.id, *m_commands).simplified(), {}, [this, id = p.id] { openManual(id); }});
    // Manual texts are long; only their beginning is shown, but all is searched.
    FinderDialog(std::move(list), this).exec();
}

// ================================================================== files ===

static const char *const kOpenFilter = "All songs (*.lavender *.it *.xm *.s3m *.mod);;Lavender songs (*.lavender);;Other trackers (*.it *.xm *.s3m *.mod);;All files (*)";

bool MainWindow::maybeSave()
{
    if (!m_session->isModified()) return true;
    QMessageBox box(QMessageBox::Question, "Save your song?", QString("\"%1\" has changes that are not saved yet.").arg(m_session->displayName()), QMessageBox::NoButton, this);
    auto *yes = box.addButton("Save", QMessageBox::AcceptRole);
    auto *no = box.addButton("Don't save", QMessageBox::DestructiveRole);
    box.addButton("Cancel", QMessageBox::RejectRole);
    box.setDefaultButton(yes);
    box.exec();
    if (box.clickedButton() == yes) return save();
    return box.clickedButton() == no;
}

void MainWindow::newSong()
{
    if (!maybeSave()) return;
    m_session->replaceSong(Song::makeEmpty(8, 64), {});
    showPage(m_patternPage);
    say("A new song. Start by adding a sound with the button on the left.");
}

void MainWindow::open()
{
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(this, "Open a song", QSettings().value("songFolder", QDir::homePath()).toString(), kOpenFilter);
    if (!path.isEmpty()) openFile(path);
}

bool MainWindow::openFile(const QString &path)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const LoadResult r = Files::loadSong(path);
    QApplication::restoreOverrideCursor();
    if (!r.song) { QMessageBox::warning(this, "Could not open the song", QFileInfo(path).fileName() + "\n\n" + r.error); return false; }
    const bool native = path.endsWith(QString(".") + Files::kSongExtension, Qt::CaseInsensitive);
    Song song = *r.song;
    if (song.title.trimmed().isEmpty() && !native) song.title = QFileInfo(path).completeBaseName();
    m_session->replaceSong(std::move(song), native ? path : QString());
    remember(path);
    showPage(m_patternPage);
    if (!r.warnings.isEmpty()) QMessageBox::information(this, "The song was opened", "A few things could not be taken over exactly:\n\n- " + QStringList(r.warnings.mid(0, 12)).join("\n- "));
    say(native ? "Opened " + QFileInfo(path).fileName() + "." : QString("Opened a %1 song. The original file stays as it is; saving makes a new .lavender file.").arg(r.format));
    return true;
}

bool MainWindow::save()
{
    if (m_session->path().isEmpty()) return saveAs();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString error = Files::writeFile(m_session->path(), Files::toLavender(m_session->song()));
    QApplication::restoreOverrideCursor();
    if (!error.isEmpty()) { QMessageBox::warning(this, "Could not save", error); return false; }
    m_session->markSaved(m_session->path());
    remember(m_session->path());
    say("Saved " + QFileInfo(m_session->path()).fileName() + ".");
    return true;
}

static QString safeName(QString s)
{
    s.replace(QRegularExpression("[\\\\/:*?\"<>|]+"), " ");
    return s.simplified().isEmpty() ? QString("My song") : s.simplified();
}

bool MainWindow::saveAs()
{
    const QString folder = m_session->path().isEmpty() ? QSettings().value("songFolder", QDir::homePath()).toString() : QFileInfo(m_session->path()).path();
    const QString name = m_session->path().isEmpty() ? safeName(m_session->song().title) : QFileInfo(m_session->path()).completeBaseName();
    QString path = QFileDialog::getSaveFileName(this, "Save the song", folder + "/" + name + ".lavender", "Lavender song (*.lavender)");
    if (path.isEmpty()) return false;
    if (!path.endsWith(".lavender", Qt::CaseInsensitive)) {
        path += ".lavender";
        if (QFileInfo::exists(path) && QMessageBox::question(this, "Replace the file?", QFileInfo(path).fileName() + " already exists. Replace it?") != QMessageBox::Yes) return false;
    }
    const QString error = Files::writeFile(path, Files::toLavender(m_session->song()));
    if (!error.isEmpty()) { QMessageBox::warning(this, "Could not save", error); return false; }
    m_session->markSaved(path);
    remember(path);
    updateTitle();
    say("Saved " + QFileInfo(path).fileName() + ".");
    return true;
}

void MainWindow::exportIt()
{
    const QString folder = QSettings().value("exportFolder", QDir::homePath()).toString();
    QString path = QFileDialog::getSaveFileName(this, "Save a copy for other trackers", folder + "/" + safeName(m_session->song().title) + ".it", "Impulse Tracker song (*.it)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".it", Qt::CaseInsensitive)) path += ".it";
    QStringList warnings;
    const QString error = Files::writeFile(path, Files::toImpulseTracker(m_session->song(), &warnings));
    if (!error.isEmpty()) { QMessageBox::warning(this, "Could not save", error); return; }
    QSettings().setValue("exportFolder", QFileInfo(path).path());
    if (!warnings.isEmpty()) QMessageBox::information(this, "The copy was saved", "Some things do not exist in this format and were changed:\n\n- " + QStringList(warnings.mid(0, 12)).join("\n- "));
    say("Saved a copy as " + QFileInfo(path).fileName() + ". Keep the .lavender file for your own work.");
}

void MainWindow::remember(const QString &path)
{
    QSettings s;
    QStringList list = s.value("recent").toStringList();
    const QString full = QFileInfo(path).absoluteFilePath();
    list.removeAll(full);
    list.prepend(full);
    s.setValue("recent", QStringList(list.mid(0, 10)));
    s.setValue("songFolder", QFileInfo(full).path());
}

void MainWindow::fillRecent()
{
    m_recent->clear();
    for (const QString &path : QSettings().value("recent").toStringList()) {
        if (!QFileInfo::exists(path)) continue;
        QAction *a = m_recent->addAction(QFileInfo(path).fileName().replace('&', "&&"));
        a->setToolTip(path);
        connect(a, &QAction::triggered, this, [this, path] { if (maybeSave()) openFile(path); });
    }
    if (m_recent->isEmpty()) m_recent->addAction("Nothing yet")->setEnabled(false);
}

void MainWindow::openDemo()
{
    m_session->replaceSong(makeDemoSong(), {});
    showPage(m_patternPage);
    say(QString("The demo song. Press %1 to listen, then look around: the Helper on the right explains every cell.").arg(m_commands->keyText("play-song")));
}

void MainWindow::openDemo(const DemoSong &info)
{
    m_session->replaceSong(loadDemoSong(info), {});
    showPage(m_patternPage);
    say(QString("\"%1\" by %2. Press %3 to listen.").arg(info.title, info.composer, m_commands->keyText("play-song")));
}

// ---------------------------------------------------- safety copies ---

static QString recoveryFolder() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/recovery"; }

void MainWindow::autosave()
{
    if (!QSettings().value("autosave", true).toBool()) return;
    if (m_autosaving.valid() && m_autosaving.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    if (!m_session->isModified()) {
        if (!m_recoveryFile.isEmpty()) QFile::remove(m_recoveryFile);
        m_autosaved.reset();
        return;
    }
    if (m_autosaved == m_session->songPtr()) return;
    if (m_recoveryFile.isEmpty()) {
        QDir().mkpath(recoveryFolder());
        m_recoveryFile = recoveryFolder() + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".lavender";
        // Shows other windows of the program that this copy is in use.
        m_recoveryLock = std::make_unique<QLockFile>(m_recoveryFile + ".lock");
        m_recoveryLock->setStaleLockTime(0);
        m_recoveryLock->tryLock();
    }
    m_autosaved = m_session->songPtr();
    // Songs are never changed once made, so another thread may read this one.
    m_autosaving = std::async(std::launch::async, [song = m_autosaved, path = m_recoveryFile] { Files::writeFile(path, Files::toLavender(*song)); });
}

void MainWindow::offerRecovery()
{
    const QDir dir(recoveryFolder());
    for (const QFileInfo &f : dir.entryInfoList({"*.lavender"}, QDir::Files, QDir::Time)) {
        QLockFile lock(f.filePath() + ".lock");
        lock.setStaleLockTime(0);
        if (!lock.tryLock()) continue;         // another window is using it
        QMessageBox box(QMessageBox::Question, "Unsaved work was found",
                        QString("The program was not closed properly last time. A safety copy from %1 was found.").arg(QLocale().toString(f.lastModified(), QLocale::ShortFormat)), QMessageBox::NoButton, this);
        auto *yes = box.addButton("Open it", QMessageBox::AcceptRole);
        auto *no = box.addButton("Throw it away", QMessageBox::DestructiveRole);
        box.addButton("Ask me later", QMessageBox::RejectRole);
        box.setDefaultButton(yes);
        box.exec();
        if (box.clickedButton() == no) QFile::remove(f.filePath());
        if (box.clickedButton() != yes) continue;
        const LoadResult r = Files::loadSong(f.filePath());
        if (!r.song) { QMessageBox::warning(this, "Could not open the safety copy", r.error); continue; }
        m_session->replaceSong(*r.song, {});
        m_session->markUnsaved();
        // Written again under this window's own name before the old one goes.
        autosave();
        if (m_autosaving.valid()) m_autosaving.wait();
        if (QFileInfo(m_recoveryFile).size() > 0) QFile::remove(f.filePath());
        say("Here is your work from last time. Save it to keep it.");
        return;
    }
}

// ================================================================= events ===

void MainWindow::begin(const QString &file)
{
    if (!openAudioFromSettings(m_session))
        say("No sound output could be opened: " + m_session->audio().lastError() + " You can choose another one under File, Preferences.");
    offerRecovery();
    if (!file.isEmpty()) { openFile(file); return; }
    if (m_session->isModified() || !QSettings().value("showWelcome", true).toBool()) return;
    WelcomeDialog d(this);
    d.exec();
    switch (d.choice()) {
    case WelcomeDialog::Tour: startTour(); break;
    case WelcomeDialog::Demo: openDemo(); break;
    case WelcomeDialog::Classic:
        m_commands->usePreset(true);
        say("The classic key set is active. You can change it under Help, Change shortcuts.");
        break;
    case WelcomeDialog::Empty: say("Start by adding a sound with the button on the left."); break;
    default: break;
    }
    m_view->setFocus();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!maybeSave()) { e->ignore(); return; }
    m_session->stop();
    QSettings s;
    s.setValue("window/geometry", saveGeometry());
    s.setValue("window/state", saveState(1));
    if (m_autosaving.valid()) m_autosaving.wait();
    if (!m_recoveryFile.isEmpty()) QFile::remove(m_recoveryFile);
    if (m_manual) m_manual->close();
    e->accept();
}

static bool isSong(const QString &path)
{
    static const QStringList kinds = {"lavender", "it", "xm", "s3m", "mod"};
    return kinds.contains(QFileInfo(path).suffix().toLower());
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *e)
{
    QStringList sounds;
    for (const QUrl &u : e->mimeData()->urls()) {
        const QString path = u.toLocalFile();
        if (path.isEmpty()) continue;
        if (isSong(path)) { if (maybeSave()) openFile(path); return; }
        sounds << path;
    }
    if (!sounds.isEmpty()) m_instruments->addFiles(sounds);
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    // The space bar plays, even after clicking a button. Only when a button was
    // reached with the Tab key does the space bar press it, as usual.
    if (e->type() == QEvent::FocusIn) {
        const auto reason = static_cast<QFocusEvent *>(e)->reason();
        m_tabFocus = reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason;
    } else if (e->type() == QEvent::ShortcutOverride && m_tabFocus && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Space
               && !static_cast<QKeyEvent *>(e)->modifiers() && qobject_cast<QAbstractButton *>(o)) {
        e->accept();
        return true;
    } else if (o == this && e->type() == QEvent::WindowActivate) {
        // Back from a dialog: the next key press should write a note.
        QTimer::singleShot(0, this, [this] {
            QWidget *w = focusWidget();
            const bool typing = qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w);
            if (m_pages->currentWidget() == m_patternPage && !typing) m_view->setFocus();
        });
    }
    return QMainWindow::eventFilter(o, e);
}
