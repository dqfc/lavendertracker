#include "help.h"
#include "commands.h"
#include "theme.h"

#include <QApplication>
#include <QEvent>
#include <QPointer>
#include <QWidget>
#include <algorithm>
#include <vector>

static Commands *g_commands = nullptr;
static std::vector<QPointer<QWidget>> g_described;

Help *Help::instance()
{
    static Help *h = new Help;
    return h;
}

Help::Help() : QObject(qApp) { qApp->installEventFilter(this); }

void Help::setCommands(Commands *c)
{
    g_commands = c;
    connect(c, &Commands::keysChanged, this, [] {
        for (const auto &w : g_described)
            if (w) refresh(w);
    });
}

QString Help::tooltipHtml(const QString &title, const QString &text, const QString &keys)
{
    const Theme &t = Theme::current();
    QString html = "<div style=\"white-space:normal;\">" + span(t.accent, title.toHtmlEscaped(), true);
    if (!keys.isEmpty()) html += "&nbsp;&nbsp;" + span(t.dim, "[" + keys.toHtmlEscaped() + "]");
    // <qt> and a table keep long tooltips at a readable width.
    return "<qt><table width=\"300\"><tr><td>" + html + "<br>" + text.toHtmlEscaped() + "</div></td></tr></table></qt>";
}

void Help::describe(QWidget *w, const QString &title, const QString &text, const QString &command, const QString &page)
{
    w->setProperty("helpTitle", title);
    w->setProperty("helpText", text);
    w->setProperty("helpCommand", command);
    w->setProperty("helpPage", page);
    if (w->accessibleName().isEmpty()) w->setAccessibleName(title);
    w->setAccessibleDescription(text);
    g_described.erase(std::remove_if(g_described.begin(), g_described.end(), [w](const QPointer<QWidget> &p) { return !p || p == w; }), g_described.end());
    g_described.push_back(w);
    refresh(w);
}

void Help::refresh(QWidget *w)
{
    const Topic t = topicFor(w);
    const QString html = tooltipHtml(t.title, t.text, t.keys);
    w->setToolTip(html);
    w->setWhatsThis(html);
}

bool Help::hasHelp(const QWidget *w) { return !w->property("helpTitle").toString().isEmpty(); }

Help::Topic Help::topicFor(const QWidget *w)
{
    while (w && !hasHelp(w)) w = w->isWindow() ? nullptr : w->parentWidget();
    if (!w) return {};
    const QString command = w->property("helpCommand").toString();
    return {w->property("helpTitle").toString(), w->property("helpText").toString(),
            command.isEmpty() || !g_commands ? QString() : g_commands->keyText(command), w->property("helpPage").toString()};
}

bool Help::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Enter && o->isWidgetType()) emit hovered(topicFor(static_cast<QWidget *>(o)));
    return false;
}
