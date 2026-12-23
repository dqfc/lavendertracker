#include "commands.h"
#include "help.h"
#include "theme.h"

#include <QSettings>
#include <QWidget>

static QList<QKeySequence> parseKeys(const QString &text)
{
    QList<QKeySequence> list;
    for (const QString &part : text.split(';', Qt::SkipEmptyParts)) {
        const QKeySequence k(part.trimmed(), QKeySequence::PortableText);
        if (!k.isEmpty()) list << k;
    }
    return list;
}

static QString joinKeys(const QList<QKeySequence> &keys)
{
    QStringList parts;
    for (const QKeySequence &k : keys) parts << k.toString(QKeySequence::PortableText);
    return parts.join("; ");
}

QAction *Commands::add(const QString &id, const QString &category, const QString &name, const QString &help,
                       const QString &modern, const QString &classic, const std::function<void()> &run, Scope scope, const QString &icon)
{
    Command c;
    c.id = id;
    c.category = category;
    c.name = name;
    c.help = help;
    c.scope = scope;
    c.modernKeys = parseKeys(modern);
    c.classicKeys = classic == "=" ? c.modernKeys : parseKeys(classic);
    c.keys = c.modernKeys;
    c.action = new QAction(name, this);
    c.action->setObjectName(id);
    if (!icon.isEmpty()) c.action->setIcon(makeIcon(icon));
    QObject::connect(c.action, &QAction::triggered, this, [run] { run(); });
    if (scope == Scope::Everywhere) {
        c.action->setShortcutContext(Qt::WindowShortcut);
    } else {
        c.action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        const Scope where = scope == Scope::NoteColumn ? Scope::Pattern : scope;
        if (QWidget *w = m_scopeWidgets.count(where) ? m_scopeWidgets.at(where) : nullptr) w->addAction(c.action);
    }
    applyKeys(c);
    m_order.push_back(id);
    return (m_commands[id] = c).action;
}

void Commands::applyKeys(Command &c)
{
    if (c.scope == Scope::NoteColumn) {
        // The pattern editor looks these up itself, because they are plain
        // keys that mean something else in the other columns. The tab makes
        // the menu show the key anyway.
        c.action->setText(c.keys.isEmpty() ? c.name : c.name + '\t' + c.keys.first().toString(QKeySequence::NativeText));
    } else {
        c.action->setShortcuts(c.keys);
    }
    const QString keys = c.keys.isEmpty() ? QString() : c.keys.first().toString(QKeySequence::NativeText);
    c.action->setToolTip(Help::tooltipHtml(c.name.endsWith("...") ? c.name.chopped(3) : c.name, c.help, keys));
    c.action->setStatusTip(c.help);
}

const Command *Commands::find(const QString &id) const
{
    const auto it = m_commands.find(id);
    return it == m_commands.end() ? nullptr : &it->second;
}

QAction *Commands::action(const QString &id) const
{
    const Command *c = find(id);
    Q_ASSERT_X(c, "Commands::action", qPrintable("no such command: " + id));
    return c ? c->action : nullptr;
}

QString Commands::keyText(const QString &id, bool all) const
{
    const Command *c = find(id);
    if (!c || c->keys.isEmpty()) return {};
    if (!all) return c->keys.first().toString(QKeySequence::NativeText);
    QStringList parts;
    for (const QKeySequence &k : c->keys) parts << k.toString(QKeySequence::NativeText);
    return parts.join(" or ");
}

QString Commands::commandFor(Scope scope, const QKeySequence &key) const
{
    for (const auto &entry : m_commands)
        if (entry.second.scope == scope && entry.second.keys.contains(key)) return entry.first;
    return {};
}

void Commands::loadKeys()
{
    QSettings s;
    m_classic = s.value("keys/preset").toString() == "classic";
    s.beginGroup("keys/custom");
    for (auto &entry : m_commands) {
        Command &c = entry.second;
        c.keys = s.contains(c.id) ? parseKeys(s.value(c.id).toString()) : m_classic ? c.classicKeys : c.modernKeys;
        applyKeys(c);
    }
    emit keysChanged();
}

void Commands::setKeys(const QString &id, const QList<QKeySequence> &keys)
{
    Command &c = m_commands.at(id);
    c.keys = keys;
    applyKeys(c);
    QSettings().setValue("keys/custom/" + id, joinKeys(keys));
    emit keysChanged();
}

void Commands::resetKey(const QString &id)
{
    Command &c = m_commands.at(id);
    c.keys = m_classic ? c.classicKeys : c.modernKeys;
    applyKeys(c);
    QSettings().remove("keys/custom/" + id);
    emit keysChanged();
}

void Commands::usePreset(bool classic)
{
    QSettings s;
    s.setValue("keys/preset", classic ? "classic" : "modern");
    s.remove("keys/custom");
    loadKeys();
}

QStringList Commands::conflicts(const QString &id, const QKeySequence &key) const
{
    const Command *me = find(id);
    QStringList out;
    const auto overlap = [](Scope a, Scope b) {
        if (a == b || a == Scope::Everywhere || b == Scope::Everywhere) return true;
        const auto inPattern = [](Scope s) { return s == Scope::Pattern || s == Scope::NoteColumn; };
        return inPattern(a) && inPattern(b);
    };
    for (const auto &entry : m_commands)
        if (entry.first != id && me && overlap(me->scope, entry.second.scope) && entry.second.keys.contains(key))
            out << entry.first;
    return out;
}

QString Commands::scopeText(Scope s)
{
    switch (s) {
    case Scope::Pattern: return "In the pattern";
    case Scope::NoteColumn: return "In the note column";
    case Scope::Sound: return "On the Sound page";
    default: return "Everywhere";
    }
}
