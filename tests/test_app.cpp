// Tests of the window: that everything is explained, that shortcuts and links
// are in order, and that the usual tasks work from the keyboard.
#include "app/commands.h"
#include "app/dialogs.h"
#include "app/effect_chooser.h"
#include "app/help.h"
#include "app/instrument_panel.h"
#include "app/main_window.h"
#include "app/manual.h"
#include "app/pattern_view.h"
#include "app/session.h"
#include "app/theme.h"
#include "app/tutorial.h"
#include "core/demo_song.h"
#include "io/demo_songs.h"
#include "core/starter_sounds.h"
#include "io/files.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QtTest>

// Controls without an explanation of their own or of something around them.
static QStringList unexplained(QWidget *root)
{
    QStringList list;
    for (QWidget *w : root->findChildren<QWidget *>()) {
        const bool control = qobject_cast<QAbstractButton *>(w) || qobject_cast<QAbstractSlider *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QComboBox *>(w)
                             || qobject_cast<QLineEdit *>(w) || qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QAbstractItemView *>(w);
        // Scroll bars, and the parts that Qt builds into its own widgets.
        if (!control || qobject_cast<QScrollBar *>(w) || w->objectName().startsWith("qt_")) continue;
        bool ok = false;
        for (QWidget *p = w; p && p != root && !ok; p = p->parentWidget()) {
            ok = Help::hasHelp(p) && p->property("helpText").toString().size() > 15;
            if (qobject_cast<QDialogButtonBox *>(p)) ok = true;    // OK, Cancel, Close
        }
        if (!ok) {
            auto *b = qobject_cast<QAbstractButton *>(w);
            list << QString("%1 \"%2\" in %3").arg(w->metaObject()->className(), b ? b->text() : w->objectName(), w->parentWidget() ? w->parentWidget()->metaObject()->className() : "");
        }
    }
    return list;
}

class TestApp : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    std::unique_ptr<MainWindow> m_window;
    Session *s = nullptr;
    PatternView *v = nullptr;
    Commands *c = nullptr;

    const Cell &cell(int row, int ch) { return s->song().pattern(s->pattern())->at(row, ch); }
    void key(int k, Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(v, Qt::Key(k), m); }
    void run(const char *id) { c->action(id)->trigger(); }
    void addSound(const Instrument &ins) { m_window->findChild<InstrumentPanel *>()->addInstrument(ins); }

private slots:
    void initTestCase()
    {
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        qputenv("XDG_DATA_HOME", m_dir.path().toUtf8());
        Theme::apply(true);
    }

    void init()
    {
        m_window = std::make_unique<MainWindow>();
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        m_window->activateWindow();
        s = m_window->session();
        v = m_window->patternView();
        c = m_window->commands();
        v->setFocus();
    }

    void cleanup() { s->markSaved({}); m_window.reset(); }

    // --- explanations ---
    void everythingIsExplained()
    {
        s->replaceSong(makeDemoSong(), {});
        QStringList missing = unexplained(m_window.get());
        const auto dialog = [&](QDialog *d) {
            d->show();
            for (const QString &x : unexplained(d)) missing << d->windowTitle() + ": " + x;
            QVERIFY2(!d->windowTitle().isEmpty(), d->metaObject()->className());
            delete d;
        };
        dialog(new EffectChooser(s, v, m_window.get()));
        dialog(new ChordDialog(s, v, m_window.get()));
        dialog(new ShortcutsDialog(c, m_window.get()));
        dialog(new PreferencesDialog(s, m_window.get()));
        dialog(new ExportDialog(s, m_window.get()));
        dialog(new StemsDialog(s, m_window.get()));
        dialog(new EchoDialog(m_window.get()));
        dialog(new SoundLibraryDialog(s, m_window.get()));
        dialog(new DemoSongsDialog(s, m_window.get()));
        dialog(new ManualWindow(c, m_window.get()));
        dialog(new FinderDialog({}, m_window.get()));
        QVERIFY2(missing.isEmpty(), qPrintable("\n" + missing.join('\n')));
    }

    void helpPointsToRealThings()
    {
        s->replaceSong(makeDemoSong(), {});
        for (QWidget *w : qApp->allWidgets()) {
            const QString page = w->property("helpPage").toString(), command = w->property("helpCommand").toString();
            if (!page.isEmpty()) QVERIFY2(!Manual::title(page).isEmpty(), qPrintable(page + " for " + w->property("helpTitle").toString()));
            if (!command.isEmpty()) QVERIFY2(c->find(command), qPrintable(command));
        }
        for (const QString &id : c->ids()) {
            QVERIFY2(c->find(id)->help.size() > 8 && c->find(id)->help.endsWith('.'), qPrintable(id));
            QVERIFY2(!c->find(id)->name.isEmpty() && !c->find(id)->category.isEmpty(), qPrintable(id));
        }
    }

    void manualIsComplete()
    {
        const QStringList problems = Manual::check(*c);
        QVERIFY2(problems.isEmpty(), qPrintable("\n" + problems.join('\n')));
        QVERIFY(Manual::standalone(*c).size() > 80000);
        ManualWindow w(c);
        for (const ManualPage &p : Manual::pages()) w.openPage(p.id);
    }

    void shortcutsDoNotCollide()
    {
        for (bool classic : {false, true}) {
            c->usePreset(classic);
            for (const QString &id : c->ids())
                for (const QKeySequence &k : c->find(id)->keys) {
                    const QStringList others = c->conflicts(id, k);
                    QVERIFY2(others.isEmpty(), qPrintable(QString("%1: %2 and %3").arg(k.toString(), id, others.join(' '))));
                }
        }
        c->usePreset(false);
        for (const char *id : {"play-pattern", "play-song", "save", "undo", "note-off", "choose-effect", "manual"}) QVERIFY(!c->keyText(id).isEmpty());
    }

    void changingShortcuts()
    {
        c->setKeys("save", {QKeySequence("Ctrl+J")});
        QCOMPARE(c->keyText("save"), QString("Ctrl+J"));
        QVERIFY(Manual::html("first-song", *c).contains("Ctrl+J"));
        c->loadKeys();                         // from the settings
        QCOMPARE(c->keyText("save"), QString("Ctrl+J"));
        c->resetKey("save");
        QCOMPARE(c->keyText("save"), QString("Ctrl+S"));
    }

    // --- writing music ---
    void typingNotes()
    {
        addSound(makeStarterSound("organ"));
        s->setStep(2);
        key(Qt::Key_Z);
        QCOMPARE(int(cell(0, 0).note), kNoteMiddleC);
        QCOMPARE(int(cell(0, 0).instr), 1);
        QCOMPARE(v->row(), 2);
        key(Qt::Key_S);
        QCOMPARE(int(cell(2, 0).note), kNoteMiddleC + 1);
        key(Qt::Key_1);
        QCOMPARE(int(cell(4, 0).note), int(kNoteOff));
        key(Qt::Key_1, Qt::ShiftModifier);
        QCOMPARE(int(cell(6, 0).note), int(kNoteCut));
        run("undo");
        QVERIFY(cell(6, 0).isEmpty());
        run("redo");
        QCOMPARE(int(cell(6, 0).note), int(kNoteCut));
        // Backspace takes back the last note.
        s->setStep(1);
        v->setCursor(20, 0, NoteField);
        key(Qt::Key_Z);
        key(Qt::Key_Backspace);
        QVERIFY(cell(20, 0).isEmpty());
        QCOMPARE(v->row(), 20);
    }

    void typingValues()
    {
        v->setCursor(0, 1, VolumeField);
        s->setStep(0);
        key(Qt::Key_3);
        key(Qt::Key_0);
        QCOMPARE(cell(0, 1).volCmd, VolCmd::Volume);
        QCOMPARE(int(cell(0, 1).vol), 30);
        v->setCursor(1, 1, EffectField_);
        key(Qt::Key_D);
        key(Qt::Key_0);
        key(Qt::Key_4);
        QCOMPARE(cell(1, 1).effectLetter(), 'D');
        QCOMPARE(int(cell(1, 1).param), 4);
    }

    // Clicking anywhere around the pattern must not take the keys away from it.
    void clicksLeaveTheKeysToThePattern()
    {
        addSound(makeStarterSound("kick"));
        for (const char *name : {"HelperPanel", "InstrumentPanel", "PianoWidget", "QToolBar"})
            for (QWidget *w : m_window->findChildren<QWidget *>()) {
                if (w->metaObject()->className() != QByteArray(name) || !w->isVisible()) continue;
                for (QWidget *part : w->findChildren<QWidget *>()) {
                    // Fields where you type a number, and buttons that open something, are different.
                    if (!part->isVisible() || qobject_cast<QAbstractButton *>(part) || qobject_cast<QComboBox *>(part) || qobject_cast<QAbstractSpinBox *>(part) || qobject_cast<QLineEdit *>(part)) continue;
                    QTest::mouseClick(part, Qt::LeftButton);
                    QVERIFY2(m_window->focusWidget() == v, qPrintable(QString("%1 in %2").arg(part->metaObject()->className(), name)));
                }
            }
    }

    void practiceModeWritesNothing()
    {
        addSound(makeStarterSound("kick"));
        run("write-mode");
        key(Qt::Key_Z);
        QVERIFY(cell(0, 0).isEmpty());
        QCOMPARE(v->row(), 0);
        run("write-mode");
        key(Qt::Key_Z);
        QVERIFY(!cell(0, 0).isEmpty());
    }

    void blocks()
    {
        addSound(makeStarterSound("kick"));
        s->setStep(4);
        for (int k : {Qt::Key_Z, Qt::Key_X, Qt::Key_C, Qt::Key_V}) key(k);
        v->setCursor(0, 0, NoteField);
        v->setCursor(15, 0, ParamField, true);
        run("copy");
        v->clearSelection();
        v->setCursor(16, 2, NoteField);
        run("paste");
        for (int r : {0, 4, 8, 12}) QCOMPARE(cell(16 + r, 2), cell(r, 0));
        v->setCursor(16, 2, NoteField);
        run("nudge-up-big");
        QCOMPARE(int(cell(16, 2).note), kNoteMiddleC + 12);
        // Smooth volume change.
        v->setCursor(0, 3, NoteField);
        s->edit("test", ChangedPatterns, [](Song &x) { Pattern &p = x.editPattern(0); p.at(0, 3).volCmd = p.at(8, 3).volCmd = VolCmd::Volume; p.at(0, 3).vol = 0; p.at(8, 3).vol = 64; });
        v->setCursor(0, 3, VolumeField);
        v->setCursor(8, 3, VolumeField, true);
        run("interpolate");
        QCOMPARE(int(cell(4, 3).vol), 32);
        v->clearSelection();
        v->setCursor(0, 0, NoteField);
        v->addEcho(3, 50);
        QCOMPARE(int(cell(3, 1).note), int(cell(0, 0).note));
        v->setCursor(0, 4, NoteField);
        v->insertChord({0, 4, 7}, false);
        QCOMPARE(int(cell(0, 5).note) - int(cell(0, 4).note), 4);
        QCOMPARE(int(cell(0, 6).note) - int(cell(0, 4).note), 7);
    }

    void classicKeys()
    {
        addSound(makeStarterSound("kick"));
        c->usePreset(true);
        key(Qt::Key_1);
        QCOMPARE(int(cell(0, 0).note), int(kNoteCut));
        v->setCursor(0, 0, NoteField);
        key(Qt::Key_Period);                   // clears instead of playing
        QVERIFY(cell(0, 0).isEmpty());
        c->usePreset(false);
        v->setCursor(0, 0, NoteField);
        key(Qt::Key_Period);
        QCOMPARE(int(cell(0, 0).note), kNoteMiddleC + 14);
    }

    // --- playing and saving ---
    void playing()
    {
        s->replaceSong(makeDemoSong(), {});
        run("play-song");
        QTRY_VERIFY_WITH_TIMEOUT(s->position().row >= 2, 3000);
        QCOMPARE(s->position().mode, PlayMode::Song);
        run("play-pattern");                   // while playing, this stops
        QTRY_COMPARE(s->position().mode, PlayMode::Stopped);
        run("play-pattern");
        QCOMPARE(s->position().mode, PlayMode::Pattern);
        run("stop");
    }

    void demoSongsWindow()
    {
        s->edit("test", ChangedSettings, [](Song &x) { x.title = "My own"; });
        const SongPtr mine = s->songPtr();
        {
            DemoSongsDialog d(s, m_window.get());
            d.setModal(true);                  // as exec() does
            d.show();
            d.activateWindow();
            auto *list = d.findChild<QTreeWidget *>();
            QTRY_VERIFY(list->hasFocus());     // ready for the keyboard at once
            QCOMPARE(list->topLevelItemCount(), int(demoSongs().size()));
            auto *listen = [&] { for (auto *b : d.findChildren<QPushButton *>()) if (b->text() == "Listen") return b; return static_cast<QPushButton *>(nullptr); }();
            QVERIFY(listen);
            // Listening borrows the player and leaves the open song alone.
            QTest::keyClick(list, Qt::Key_Space);
            QVERIFY(s->isPlayingExample());
            QCOMPARE(listen->text(), QString("Stop"));
            list->setCurrentItem(list->topLevelItem(3));
            QVERIFY(s->isPlayingExample());
            QCOMPARE(QString(d.chosen().file), QString("black-squadron.xm"));
            QCOMPARE(s->position().mode, PlayMode::Stopped);
            QTest::mouseClick(listen, Qt::LeftButton);
            QVERIFY(!s->isPlayingExample());
            QTest::mouseClick(listen, Qt::LeftButton);
            QVERIFY(s->isPlayingExample());
            // When the song is over, the button offers to play it again.
            s->audio().with([](Player &p) { p.stop(); });
            QTRY_COMPARE(listen->text(), QString("Listen"));
            QTest::mouseClick(listen, Qt::LeftButton);
            QVERIFY(s->isPlayingExample());
            d.reject();
            QVERIFY(!s->isPlayingExample());
            QCOMPARE(s->songPtr(), mine);
        }
        // From the menu: choose the last one and press Enter.
        s->markSaved({});
        QTimer::singleShot(0, this, [] {
            auto *d = qobject_cast<DemoSongsDialog *>(QApplication::activeModalWidget());
            if (!d) return;
            auto *list = d->findChild<QTreeWidget *>();
            list->setCurrentItem(list->topLevelItem(list->topLevelItemCount() - 1));
            QTest::keyClick(list, Qt::Key_Return);
            if (d->isVisible()) d->reject();
        });
        run("demo");
        QCOMPARE(s->song().title, QString(demoSongs().back().title));
        for (const DemoSong &d : demoSongs()) {
            m_window->openDemoSong(d);
            QCOMPARE(s->song().title, QString(d.title));
            QVERIFY(!s->isModified() && s->path().isEmpty());
        }
    }

    void stemsWindow()
    {
        s->replaceSong(makeDemoSong(), {});
        StemsDialog d(s, m_window.get());
        d.show();
        auto *list = d.findChild<QTreeWidget *>();
        const auto press = [&](const QString &text) { for (auto *b : d.findChildren<QPushButton *>()) if (b->text() == text) { QTest::mouseClick(b, Qt::LeftButton); return b->isEnabled(); } return false; };
        const auto exportButton = [&] { for (auto *b : d.findChildren<QPushButton *>()) if (b->text() == "Export...") return b; return static_cast<QPushButton *>(nullptr); }();
        QVERIFY(exportButton && exportButton->isEnabled());
        const int channels = list->topLevelItemCount();
        QVERIFY(channels > 3);
        QCOMPARE(int(d.stems().size()), channels);

        const QString own = list->topLevelItem(2)->text(1);
        // Several parts in one file, whatever way they got the same name.
        list->clearSelection();
        for (int i : {0, 1}) list->topLevelItem(i)->setSelected(true);
        d.combine("Drums/loud");
        QCOMPARE(int(d.stems().size()), channels - 1);
        QCOMPARE(d.stems()[0].name, QString("Drums loud"));
        QCOMPARE(int(d.stems()[0].numbers.size()), 2);
        list->topLevelItem(2)->setText(1, "drums LOUD");
        QCOMPARE(int(d.stems()[0].numbers.size()), 3);
        list->topLevelItem(2)->setText(1, " ? ");            // nothing left: its own name again
        QCOMPARE(list->topLevelItem(2)->text(1), own);
        QCOMPARE(int(d.stems().size()), channels - 1);

        press("Untick all");
        QVERIFY(d.stems().empty() && !exportButton->isEnabled());
        list->topLevelItem(1)->setCheckState(0, Qt::Checked);
        QCOMPARE(int(d.stems().size()), 1);
        press("Tick all");
        QCOMPARE(int(d.stems().size()), channels - 1);

        auto *by = d.findChild<QComboBox *>();
        by->setCurrentIndex(1);
        QVERIFY(d.by() == Files::StemsBy::Instrument);
        QCOMPARE(list->topLevelItemCount(), int(Files::stemParts(s->song(), Files::StemsBy::Instrument).size()));

        // A song without notes has nothing to export.
        s->replaceSong(Song::makeEmpty(4, 16), {});
        StemsDialog empty(s, m_window.get());
        QVERIFY(empty.stems().empty());

        // From the button to the files, answering the windows that come up.
        Song small = Song::makeEmpty(3, 8);
        small.title = "Mine: first/last";
        small.addInstrument(makeStarterSound("kick"));
        for (int c : {0, 1}) { small.editPattern(0).at(c * 2, c).note = kNoteMiddleC; small.editPattern(0).at(c * 2, c).instr = 1; }
        s->replaceSong(std::move(small), {});
        QTemporaryDir place;
        QStringList asked;
        QTimer answer;
        connect(&answer, &QTimer::timeout, this, [&] {
            QWidget *top = QApplication::activeModalWidget();
            if (auto *files = qobject_cast<QFileDialog *>(top)) {
                files->findChild<QLineEdit *>("fileNameEdit")->setText(place.path());
                static_cast<QDialog *>(files)->accept();
            } else if (auto *box = qobject_cast<QMessageBox *>(top)) {
                asked << box->windowTitle();
                QAbstractButton *yes = box->button(QMessageBox::Yes);
                (yes ? yes : box->button(QMessageBox::Ok))->click();
            }
        });
        answer.start(20);
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        const QDir folder(place.filePath("Mine first last stems"));
        for (int round : {1, 2}) {
            StemsDialog again(s, m_window.get());
            again.show();
            for (auto *b : again.findChildren<QPushButton *>()) if (b->text() == "Export...") QTest::mouseClick(b, Qt::LeftButton);
            QCOMPARE(again.result(), int(QDialog::Accepted));
            QCOMPARE(folder.entryList(QDir::Files).size(), 2);
            QCOMPARE(asked, round == 1 ? QStringList({"Finished"}) : QStringList({"Finished", "Replace the files?", "Finished"}));
        }
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
        s->replaceSong(makeDemoSong(), {});
    }

    // Channels that are scrolled half out of view must not cover the row numbers.
    void rowNumbersStayReadable()
    {
        s->replaceSong(Song::makeEmpty(32, 64), {});
        s->edit("test", ChangedAll, [](Song &x) {
            for (int c = 0; c < 32; ++c) { x.channels[size_t(c)].name = "Channel"; for (int r = 0; r < 64; ++r) x.editPattern(0).at(r, c).note = kNoteMiddleC; }
        });
        v->setCursor(0, 31, NoteField);
        QScrollBar *bar = v->horizontalScrollBar();
        QVERIFY(bar->maximum() > bar->singleStep());
        const auto numbers = [&] { return v->viewport()->grab(QRect(0, 0, v->cellRect(0, 0).x() + bar->value() - 1, v->viewport()->height())).toImage(); };
        bar->setValue(0);
        const QImage before = numbers();
        for (int part : {1, 2, 3}) {
            bar->setValue(bar->singleStep() * part / 4);
            QCOMPARE(numbers(), before);
        }
    }

    void savingAndOpening()
    {
        s->replaceSong(makeDemoSong(), {});
        const QString path = m_dir.filePath("demo.lavender");
        QCOMPARE(Files::writeFile(path, Files::toLavender(s->song())), QString());
        QVERIFY(m_window->openFile(path));
        QCOMPARE(s->path(), path);
        QVERIFY(!s->isModified());
        QCOMPARE(s->song().patterns.size(), makeDemoSong().patterns.size());
        s->edit("test", ChangedSettings, [](Song &x) { x.tempo = 99; });
        QVERIFY(s->isModified());
        run("save");
        QVERIFY(!s->isModified());
        QCOMPARE(Files::loadSong(path).song->tempo, 99);
        run("undo");
        QVERIFY(s->isModified());
    }

    // --- the guided tour, done by a very quick student ---
    void guidedTour()
    {
        m_window->startTour();
        Tutorial *t = m_window->tutorial();
        t->setPause(1);
        const auto next = [&] { for (auto *b : t->findChildren<QPushButton *>()) if (b->text() == "Next" || b->text() == "Finish") { QTest::mouseClick(b, Qt::LeftButton); return; } };
        const auto reached = [&](int step) { return QTest::qWaitFor([&] { return t->index() == step; }, 4000); };
        QCOMPARE(t->index(), 0);
        next();
        addSound(makeStarterSound("kick"));
        QVERIFY(reached(2));
        QCOMPARE(m_window->focusWidget(), static_cast<QWidget *>(v));   // still, after clicking Next
        key(Qt::Key_Z);
        QVERIFY(reached(3));
        run("step-4");
        QVERIFY(reached(4));
        v->setCursor(4, 0, NoteField);
        for (int i = 0; i < 3; ++i) key(Qt::Key_Z);
        QVERIFY(reached(5));
        run("play-pattern");
        QVERIFY(reached(6));
        run("play-pattern");
        QVERIFY(reached(7));
        addSound(makeStarterSound("snare"));
        QVERIFY(reached(8));
        for (int r : {4, 12}) { v->setCursor(r, 1, NoteField); key(Qt::Key_Z); }
        QVERIFY(reached(9));
        v->setCursor(0, 2, NoteField);
        key(Qt::Key_Z);
        v->setCursor(0, 2, NoteField);
        v->repeatEvery(2);
        QVERIFY(reached(10));
        v->setCursor(2, 2, VolumeField);
        key(Qt::Key_3);
        key(Qt::Key_0);
        QVERIFY(reached(11));
        v->setCursor(0, 3, NoteField);
        for (int k : {Qt::Key_Z, Qt::Key_C, Qt::Key_B}) key(k);
        QVERIFY(reached(12));
        v->setCursor(0, 3, NoteField);
        v->setEffect('H', 0x46);
        QVERIFY(reached(13));
        next();
        run("pattern-copy");
        QVERIFY(reached(15));
        run("play-song");
        QVERIFY(reached(16));
        s->stop();
        s->markSaved(m_dir.filePath("tour.lavender"));
        QVERIFY(reached(17));
        next();
        QVERIFY(!t->isRunning());
    }
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("LavenderTrackerTest");
    QApplication::setApplicationName("LavenderTrackerTest");
    QSettings::setDefaultFormat(QSettings::IniFormat);     // a file, also on Windows
    TestApp t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_app.moc"
