// The smaller dialogs.
#pragma once

#include "../core/song.h"
#include "../io/files.h"

#include <QDialog>
#include <functional>

class Commands;
class Session;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;
struct DemoSong;

// "Find anything" (Ctrl+F): type a few letters to find commands, effects,
// sounds and manual pages.
class FinderDialog : public QDialog {
    Q_OBJECT
public:
    struct Entry { QString kind, title, detail, keys; std::function<void()> run; };
    FinderDialog(std::vector<Entry> entries, QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void search(const QString &text);
    void choose();
    std::vector<Entry> m_entries;
    std::vector<int> m_shown;
    QLineEdit *m_edit;
    QListWidget *m_list;
    QLabel *m_detail;
};

class ShortcutsDialog : public QDialog {
    Q_OBJECT
public:
    ShortcutsDialog(Commands *commands, QWidget *parent = nullptr);

private:
    void fill();
    void showCurrent();
    void apply(bool addToExisting);
    QString currentId() const;
    Commands *m_commands;
    QComboBox *m_preset;
    QLineEdit *m_filter;
    QTreeWidget *m_tree;
    QLabel *m_about, *m_warning;
    QKeySequenceEdit *m_edit;
    QPushButton *m_set, *m_add, *m_clear, *m_reset;
};

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    PreferencesDialog(Session *session, QWidget *parent = nullptr);

signals:
    void themeChanged();

private:
    void applyAudio();
    Session *m_session;
    QComboBox *m_theme, *m_device, *m_buffer, *m_quality, *m_layout;
    QLabel *m_audioState;
    QCheckBox *m_autosave, *m_welcome;
};

// Applies the saved sound settings; used at startup and by the preferences.
bool openAudioFromSettings(Session *session);

class ExportDialog : public QDialog {
    Q_OBJECT
public:
    ExportDialog(Session *session, QWidget *parent = nullptr);

private:
    void run();
    Session *m_session;
    QComboBox *m_quality;
    QCheckBox *m_normalize;
    QDoubleSpinBox *m_fade;
};

// Takes the song apart into one sound file per channel or instrument.
class StemsDialog : public QDialog {
    Q_OBJECT
public:
    explicit StemsDialog(Session *session, QWidget *parent = nullptr);
    std::vector<Files::Stem> stems() const;    // what is ticked, by file
    Files::StemsBy by() const;
    // Gives the selected parts one file together.
    void combine(const QString &name);

private:
    void fill();
    void changed(QTreeWidgetItem *item, int column);
    void updateState();
    void run();
    Session *m_session;
    double m_seconds;                          // the length of the song
    QComboBox *m_by, *m_quality;
    QTreeWidget *m_list;
    QPushButton *m_together, *m_export;
    QDoubleSpinBox *m_fade;
    QLabel *m_summary;
};

class EchoDialog : public QDialog {
    Q_OBJECT
public:
    explicit EchoDialog(QWidget *parent = nullptr);
    int rows() const;
    int percent() const;

private:
    QSpinBox *m_rows, *m_percent;
};

// A list of finished songs. Accepted means: open chosen().
class DemoSongsDialog : public QDialog {
    Q_OBJECT
public:
    explicit DemoSongsDialog(Session *session, QWidget *parent = nullptr);
    const DemoSong &chosen() const;

protected:
    void done(int r) override;

private:
    void select();
    void listen(bool on);
    Session *m_session;
    QTreeWidget *m_list;
    QLabel *m_about;
    QPushButton *m_listen;
    QTimer *m_watch;                           // notices when the song is over
};

class WelcomeDialog : public QDialog {
    Q_OBJECT
public:
    enum Choice { Nothing, Tour, Demo, Empty, Classic };
    explicit WelcomeDialog(QWidget *parent = nullptr);
    Choice choice() const { return m_choice; }

private:
    Choice m_choice = Nothing;
};
