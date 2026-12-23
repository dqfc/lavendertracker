// The list of instruments on the left, and the dialog for browsing the
// built-in sounds.
#pragma once

#include "../core/song.h"

#include <QDialog>
#include <QListWidget>
#include <QWidget>

class Session;
class QLabel;
class QPushButton;
class QToolButton;
class QTreeWidget;

class InstrumentPanel : public QWidget {
    Q_OBJECT
public:
    explicit InstrumentPanel(Session *session, QWidget *parent = nullptr);
    QListWidget *list() { return m_list; }
    QToolButton *addButton() { return m_add; }

public slots:
    void openLibrary();
    void loadFiles();                          // asks for files
    void addFiles(const QStringList &paths);
    void addEmpty();
    void importFromSong();
    void addInstrument(const Instrument &ins);
    void duplicate();
    void remove();
    void rename();

signals:
    void message(const QString &text);
    void openSoundPage();

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    void rebuild();
    Session *m_session;
    QListWidget *m_list;
    QToolButton *m_add, *m_copy, *m_remove;
    QLabel *m_empty;
    bool m_updating = false;
};

class SoundLibraryDialog : public QDialog {
    Q_OBJECT
public:
    SoundLibraryDialog(Session *session, QWidget *parent = nullptr);

signals:
    void chosen(const Instrument &ins);

protected:
    void done(int r) override;

private:
    void select();
    void addCurrent();
    Session *m_session;
    QTreeWidget *m_tree;
    QLabel *m_about;
    QPushButton *m_addButton;
};
