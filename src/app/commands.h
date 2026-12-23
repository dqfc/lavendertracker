// The list of everything the user can do.
//
// Each command has a name, a plain-English description and one or more
// shortcuts. Menus, tooltips, the shortcut editor, "Find anything" and the
// manual's shortcut pages are all made from this list, so a changed shortcut
// shows up correctly everywhere.
#pragma once

#include <QAction>
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <functional>
#include <map>

enum class Scope {
    Everywhere,                                // works in the whole main window
    Pattern,                                   // only while the pattern has focus
    NoteColumn,                                // ... and the cursor is on a note
    Sound                                      // only on the Sound page
};

struct Command {
    QString id, category, name, help;
    Scope scope = Scope::Everywhere;
    QList<QKeySequence> modernKeys, classicKeys, keys;
    QAction *action = nullptr;
};

class Commands : public QObject {
    Q_OBJECT
public:
    explicit Commands(QObject *parent = nullptr) : QObject(parent) {}

    // Shortcuts are written "Ctrl+S; F12". `classic` is the alternative used
    // by the "Classic tracker" preset; "=" means the same as modern.
    QAction *add(const QString &id, const QString &category, const QString &name, const QString &help,
                 const QString &modern, const QString &classic, const std::function<void()> &run,
                 Scope scope = Scope::Everywhere, const QString &icon = {});
    // Pattern and Sound commands only work inside this widget.
    void setScopeWidget(Scope scope, QWidget *w) { m_scopeWidgets[scope] = w; }

    const std::vector<QString> &ids() const { return m_order; }
    const Command *find(const QString &id) const;
    QAction *action(const QString &id) const;
    // "Ctrl+S", or "" if there is none. all: every alternative, with "or".
    QString keyText(const QString &id, bool all = false) const;
    // The command a key press means in a scope whose keys are handled by hand.
    QString commandFor(Scope scope, const QKeySequence &key) const;

    // --- changing shortcuts ---
    void loadKeys();
    void setKeys(const QString &id, const QList<QKeySequence> &keys);
    void resetKey(const QString &id);
    void usePreset(bool classic);
    bool isClassic() const { return m_classic; }
    // Other commands that would react to this key in the same place.
    QStringList conflicts(const QString &id, const QKeySequence &key) const;
    static QString scopeText(Scope s);

signals:
    void keysChanged();

private:
    void applyKeys(Command &c);
    std::map<QString, Command> m_commands;
    std::vector<QString> m_order;
    std::map<Scope, QWidget *> m_scopeWidgets;
    bool m_classic = false;
};
