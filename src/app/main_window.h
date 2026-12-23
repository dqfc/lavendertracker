// The main window: puts the pages and panels together, and defines all the
// commands (menus, toolbar and shortcuts) in one place.
#pragma once

#include "../core/song.h"

#include <QElapsedTimer>
#include <QLockFile>
#include <QMainWindow>
#include <future>
#include <memory>
#include <vector>

class Commands;
class HelperPanel;
class InstrumentPage;
class InstrumentPanel;
class ManualWindow;
class OrderStrip;
class PatternView;
class PianoPanel;
class Session;
class SongPage;
class SoundPage;
class Tutorial;
struct DemoSong;
class QDockWidget;
class QLabel;
class QMenu;
class QSlider;
class QSpinBox;
class QTabWidget;
class QToolBar;

// The little oscilloscope and level meter in the toolbar.
class OutputMeter : public QWidget {
    Q_OBJECT
public:
    explicit OutputMeter(QWidget *parent = nullptr);
    void show(std::vector<float> wave, float left, float right);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    std::vector<float> m_wave;
    float m_left = 0, m_right = 0;
    int m_clip = 0;                            // frames left to show the warning
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Called once the window is visible: recovery, welcome, or a file.
    void begin(const QString &file);
    bool openFile(const QString &path);
    void openManual(const QString &page);
    void startTour();
    void openDemoSongs();                      // shows the list
    void openDemoSong(const DemoSong &info);

    Session *session() const { return m_session; }
    Commands *commands() const { return m_commands; }
    PatternView *patternView() const { return m_view; }
    Tutorial *tutorial() const { return m_tutorial; }
    QTabWidget *pages() const { return m_pages; }

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private slots:
    void showMessage(const QString &text);

private:
    void defineCommands();
    void buildToolBar();
    void buildMenus();
    void buildTutorial();
    void updateMenuTitles();
    void updateActions();
    void updateTitle();
    void tick();
    void say(const QString &text);

    void newSong();
    void open();
    bool save();
    bool saveAs();
    void exportIt();
    bool maybeSave();                          // false: the user pressed Cancel
    void remember(const QString &path);
    void fillRecent();
    void autosave();
    void offerRecovery();

    void playOrStop();
    void chooseEffect(const QString &id = {});
    void find();
    void saveManual();
    void showPage(QWidget *page);
    void setTheme();
    void askScaleVolumes();
    void askRepeat();

    Session *m_session;
    Commands *m_commands;
    PatternView *m_view;
    OrderStrip *m_orders;
    InstrumentPanel *m_instruments;
    SoundPage *m_sound;
    InstrumentPage *m_instrumentPage;
    SongPage *m_songPage;
    HelperPanel *m_helper;
    PianoPanel *m_piano;
    Tutorial *m_tutorial;
    ManualWindow *m_manual = nullptr;
    QTabWidget *m_pages;
    QWidget *m_patternPage;
    QDockWidget *m_instrumentDock, *m_helperDock, *m_pianoDock;
    QToolBar *m_bar;
    QSpinBox *m_octave, *m_step, *m_tempo;
    QSlider *m_volume;
    QLabel *m_volumeIcon = nullptr;
    OutputMeter *m_meter;
    QLabel *m_message, *m_where;
    QMenu *m_recent = nullptr;
    std::vector<std::pair<QMenu *, QString>> m_menus;

    std::vector<float> m_levels;
    bool m_wasPlaying = false, m_followPaused = false, m_tabFocus = false;
    int m_followOrder = -1;
    QElapsedTimer m_sinceTick, m_messageAge;

    QString m_recoveryFile;
    std::unique_ptr<QLockFile> m_recoveryLock;
    SongPtr m_autosaved;
    std::future<void> m_autosaving;
};
