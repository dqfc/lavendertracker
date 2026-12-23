#include "manual.h"

#include "../core/effects.h"
#include "../core/starter_sounds.h"
#include "commands.h"
#include "help.h"
#include "theme.h"

#include <QDialogButtonBox>
#include <QFile>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBrowser>
#include <QTextDocumentFragment>
#include <QVBoxLayout>

const std::vector<ManualPage> &Manual::pages()
{
    static const std::vector<ManualPage> list = {
        {"start", "What is a tracker?"},
        {"first-song", "Your first beat, step by step"},
        {"window", "A tour of the window"},
        {"patterns", "Patterns: writing notes"},
        {"order", "The song order"},
        {"instruments", "Instruments: adding sounds"},
        {"sound-page", "The Sound page"},
        {"instrument-page", "The Instrument page"},
        {"mixer", "The Mixer page"},
        {"timing", "Tempo, speed and beats"},
        {"effects", "Effects: how they work"},
        {"effect-list", "Effects: the complete list"},
        {"volume-column", "The volume column"},
        {"music", "A little music theory"},
        {"recipes", "Recipes: how do I...?"},
        {"files", "Saving, opening and sharing"},
        {"shortcuts", "Keyboard shortcuts"},
        {"other-trackers", "Coming from another tracker"},
        {"trouble", "When something is wrong"},
        {"glossary", "Glossary"},
    };
    return list;
}

QString Manual::title(const QString &id)
{
    for (const ManualPage &p : pages())
        if (p.id == id) return p.title;
    return {};
}

QString Manual::source(const QString &id)
{
    QFile f(":/manual/" + id + ".md");
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

// ============================================================== generated ===

// "How do I...?" becomes "how-do-i", for links to a heading.
static QString slug(const QString &heading)
{
    return heading.toLower().replace(QRegularExpression("[^a-z0-9]+"), "-").remove(QRegularExpression("^-|-$"));
}

static QString escapeCell(QString s) { return s.replace('|', "&#124;"); }

static QString effectsTable()
{
    QString md;
    for (const QString &category : effectCategories()) {
        md += "\n## " + category + "\n\n";
        for (const EffectInfo *info : effectsIn(category)) {
            const EffectInfo &e = *info;
            QString pattern = effectCode(e.letter, e.defaultParam());
            md += QString("### %1\n\n{fx:%2} %3\n\n%4\n\n*Example or tip:* %5\n\n").arg(e.name, pattern, e.summary, e.details, e.tip);
            if (!e.fields.empty()) {
                md += "| Part | Range | From | To |\n|---|---|---|---|\n";
                for (const EffectField &f : e.fields)
                    md += QString("| %1 | %2 to %3 | %4 | %5 |\n").arg(f.label).arg(f.min).arg(f.max).arg(f.lowText, f.highText);
                md += "\n";
            }
            md += QString("%1 means: %2\n\n").arg("{fx:" + pattern + "}", describeEffect(e.letter, e.defaultParam(), 6));
        }
    }
    return md;
}

static QString effectSummaryTable()
{
    QString md = "| Code | Name | What it does |\n|---|---|---|\n";
    for (const QString &category : effectCategories())
      for (const EffectInfo *info : effectsIn(category)) {
        const EffectInfo &e = *info;
        if (e.id.endsWith("-same")) continue;
        md += QString("| {fx:%1} | [%2](effect-list#%3) | %4 |\n").arg(effectCode(e.letter, e.defaultParam()), escapeCell(e.name), slug(e.name), escapeCell(e.summary));
    }
    return md;
}

static QString volumeTable()
{
    QString md = "| Type | Name | What it does |\n|---|---|---|\n";
    for (const VolumeCommandInfo &v : volumeCommands()) {
        const QChar letter = volCmdLetter(v.cmd);
        const int example = v.cmd == VolCmd::Volume ? 48 : v.cmd == VolCmd::Panning ? 32 : 3;
        md += QString("| {vol:%1%2} | %3 | %4 |\n").arg(letter).arg(example, 2, 10, QChar('0')).arg(v.name, escapeCell(v.summary));
    }
    return md;
}

static QString shortcutTables(const Commands &commands)
{
    QStringList categories;
    for (const QString &id : commands.ids()) {
        const QString c = commands.find(id)->category;
        if (!categories.contains(c)) categories << c;
    }
    QString md;
    for (const QString &category : categories) {
        QString rows;
        for (const QString &id : commands.ids()) {
            const Command *c = commands.find(id);
            if (c->category != category || c->keys.isEmpty()) continue;
            rows += QString("| **%1** | %2 | %3 |\n").arg(escapeCell(commands.keyText(id, true)), escapeCell(c->name), escapeCell(c->help));
        }
        if (!rows.isEmpty()) md += "\n## " + category + "\n\n| Key | Name | What it does |\n|---|---|---|\n" + rows;
    }
    return md;
}

static QString soundsTable()
{
    QString md, category;
    for (const StarterSound &s : starterSounds()) {
        if (s.category != category) {
            category = s.category;
            md += "\n### " + category + "\n\n| Sound | What it is |\n|---|---|\n";
        }
        md += QString("| %1 | %2 |\n").arg(escapeCell(s.name), escapeCell(s.description));
    }
    return md;
}

QString Manual::expand(const QString &markdown, const Commands &commands)
{
    QString s = markdown;
    if (s.contains("{{")) {
        s.replace("{{effects}}", effectsTable());
        s.replace("{{effect-summary}}", effectSummaryTable());
        s.replace("{{volume-column}}", volumeTable());
        s.replace("{{shortcuts}}", shortcutTables(commands));
        s.replace("{{sounds}}", soundsTable());
    }
    static const QRegularExpression keys("\\{key:([a-z0-9-]+)\\}");
    QString out;
    int last = 0;
    for (auto it = keys.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        out += s.mid(last, m.capturedStart() - last);
        const QString key = commands.keyText(m.captured(1));
        out += key.isEmpty() ? QString("(no shortcut set)") : "**" + key + "**";
        last = m.capturedEnd();
    }
    return out + s.mid(last);
}

// =============================================================== markdown ===

static QString inlineHtml(const QString &text)
{
    const Theme &t = Theme::current();
    QString s = text.toHtmlEscaped();
    s.replace("&amp;#124;", "|");
    // Inline code is set aside first, so that nothing inside it is changed.
    QStringList code;
    static const QRegularExpression ticks("`([^`]+)`");
    for (auto m = ticks.match(s); m.hasMatch(); m = ticks.match(s)) {
        s.replace(m.capturedStart(), m.capturedLength(), QString(QChar(1)) + QString::number(code.size()) + QChar(2));
        code << m.captured(1);
    }
    const auto color = [&](const char *tag, const QColor &c) {
        s.replace(QRegularExpression(QString("\\{%1:([^}]+)\\}").arg(tag)), QString("<span style=\"color:%1;font-family:" + monoCss() + ";font-weight:bold;\">\\1</span>").arg(c.name()));
    };
    color("note", t.note);
    color("ins", t.instrument);
    color("vol", t.volume);
    color("fx", t.effect);
    s.replace(QRegularExpression("\\[([^\\]]+)\\]\\(([^)]+)\\)"), "<a href=\"\\2\">\\1</a>");
    s.replace(QRegularExpression("\\*\\*([^*]+)\\*\\*"), "<b>\\1</b>");
    s.replace(QRegularExpression("(^|[^\\w*])\\*([^*]+)\\*"), "\\1<i>\\2</i>");
    for (int i = 0; i < code.size(); ++i)
        s.replace(QString(QChar(1)) + QString::number(i) + QChar(2), "<code>" + code[i] + "</code>");
    return s;
}

QString Manual::toHtml(const QString &markdown)
{
    QString html;
    const QStringList lines = markdown.split('\n');
    QString list;                              // "ul", "ol" or empty
    bool item = false;
    const auto closeItem = [&] { if (item) { html += "</li>"; item = false; } };
    const auto closeList = [&] { closeItem(); if (!list.isEmpty()) { html += "</" + list + ">"; list.clear(); } };
    static const QRegularExpression ordered("^\\d+\\. ");
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines[i];
        if (line.startsWith("```")) {
            closeList();
            QString block;
            while (++i < lines.size() && !lines[i].startsWith("```")) block += lines[i].toHtmlEscaped() + "\n";
            // Colour the parts of pattern examples by hand-written {..:..} marks.
            const Theme &t = Theme::current();
            for (const auto &c : {std::make_pair("note", t.note), std::make_pair("ins", t.instrument), std::make_pair("vol", t.volume), std::make_pair("fx", t.effect)})
                block.replace(QRegularExpression(QString("\\{%1:([^}]+)\\}").arg(c.first)), QString("<span style=\"color:%1;\">\\1</span>").arg(c.second.name()));
            html += "<table class=\"code\" width=\"100%\" cellpadding=\"10\"><tr><td><pre>" + block + "</pre></td></tr></table>";
        } else if (line.startsWith('#')) {
            closeList();
            int level = 0;
            while (level < line.size() && line[level] == '#') ++level;
            const QString title = line.mid(level).trimmed();
            html += QString("<a name=\"%1\"></a><h%2>%3</h%2>").arg(slug(title)).arg(level).arg(inlineHtml(title));
        } else if (line.startsWith("|")) {
            closeList();
            html += "<table class=\"data\" cellspacing=\"0\" cellpadding=\"6\" width=\"100%\">";
            for (int r = 0; i < lines.size() && lines[i].startsWith("|"); ++i, ++r) {
                if (lines[i].startsWith("|---")) continue;
                QString inner = lines[i].trimmed().mid(1);
                if (inner.endsWith('|')) inner.chop(1);
                html += "<tr>";
                const QString tag = r == 0 ? "th" : "td";
                for (const QString &cell : inner.split('|')) html += QString("<%1 align=\"left\" valign=\"top\">%2</%1>").arg(tag, inlineHtml(cell.trimmed()));
                html += "</tr>";
            }
            --i;
            html += "</table>";
        } else if (line.startsWith("- ") || ordered.match(line).hasMatch()) {
            const QString kind = line.startsWith("- ") ? "ul" : "ol";
            if (list != kind) { closeList(); html += "<" + kind + ">"; list = kind; }
            closeItem();
            html += "<li>" + inlineHtml(line.mid(line.indexOf(' ') + 1));
            item = true;
        } else if (item && line.startsWith("  ") && !line.trimmed().isEmpty()) {
            html += " " + inlineHtml(line.trimmed());
        } else if (line.startsWith("> ")) {
            closeList();
            QString text;
            for (; i < lines.size() && lines[i].startsWith(">"); ++i) text += lines[i].mid(1).trimmed() + " ";
            --i;
            html += "<table class=\"tip\" width=\"100%\" cellpadding=\"10\"><tr><td>" + inlineHtml(text.trimmed()) + "</td></tr></table>";
        } else if (line.trimmed().isEmpty()) {
            // A blank line ends a list, unless the list goes on after it.
            if (i + 1 < lines.size() && !list.isEmpty() && (lines[i + 1].startsWith("- ") || ordered.match(lines[i + 1]).hasMatch())) continue;
            closeList();
        } else {
            closeList();
            QString text = line;
            while (i + 1 < lines.size() && !lines[i + 1].trimmed().isEmpty() && !QString("#|>`-").contains(lines[i + 1][0]) && !ordered.match(lines[i + 1]).hasMatch())
                text += " " + lines[++i].trimmed();
            html += "<p>" + inlineHtml(text) + "</p>";
        }
    }
    closeList();
    return html;
}

static QString styleSheet()
{
    const Theme &t = Theme::current();
    return QString("body { color: %1; } a { color: %2; } h1 { color: %2; font-size: 22px; } h2 { color: %2; font-size: 17px; margin-top: 22px; } "
                   "h3 { font-size: 15px; margin-top: 16px; } code { color: %5; font-family: " + monoCss() + "; } pre { font-family: " + monoCss() + "; } p, li { line-height: 130%; } "
                   "table.code { background: %3; } table.tip { background: %3; } table.data th { background: %3; color: %4; } table.data td { border-bottom: 1px solid %6; }")
        .arg(t.text.name(), t.accent.name(), t.raised.name(), t.text.name(), t.effect.name(), t.line.name());
}

QString Manual::html(const QString &id, const Commands &commands)
{
    return "<html><head><style>" + styleSheet() + "</style></head><body>" + toHtml(expand(source(id), commands)) + "</body></html>";
}

QString Manual::plainText(const QString &id, const Commands &commands)
{
    return QTextDocumentFragment::fromHtml(toHtml(expand(source(id), commands))).toPlainText();
}

QString Manual::standalone(const Commands &commands)
{
    const Theme &t = Theme::current();
    QString body, contents = "<nav><h2>Contents</h2><ol>";
    for (const ManualPage &p : pages()) {
        contents += QString("<li><a href=\"#%1\">%2</a></li>").arg(p.id, p.title);
        QString page = toHtml(expand(source(p.id), commands));
        // Headings and links get the page's name in front, to stay unique.
        page.replace(QRegularExpression("<a name=\"([^\"]+)\"></a>"), "<a id=\"" + p.id + "--\\1\"></a>");
        page.replace(QRegularExpression("<a href=\"([a-z-]+)#([^\"]+)\">"), "<a href=\"#\\1--\\2\">");
        page.replace(QRegularExpression("<a href=\"([a-z-]+)\">"), "<a href=\"#\\1\">");
        body += QString("<section id=\"%1\">%2</section>").arg(p.id, page);
    }
    contents += "</ol></nav>";
    return "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
           "<title>Lavender Tracker manual</title><style>" + styleSheet() +
           QString("body { background: %1; font-family: sans-serif; max-width: 46em; margin: 2em auto; padding: 0 1em; line-height: 1.55; } section { border-top: 1px solid %2; margin-top: 3em; padding-top: 1em; } "
                   "table { border-collapse: collapse; } pre { margin: 0; overflow-x: auto; } h1 { font-size: 1.7em; } h2 { font-size: 1.25em; } h3 { font-size: 1.05em; }").arg(t.window.name(), t.line.name()) +
           "</style></head><body><h1>Lavender Tracker manual</h1>" + contents + body + "</body></html>\n";
}

QStringList Manual::check(const Commands &commands)
{
    QStringList problems;
    std::map<QString, QString> html;
    for (const ManualPage &p : pages()) {
        const QString src = source(p.id);
        static const QRegularExpression key("\\{key:([^}]*)\\}");
        for (auto it = key.globalMatch(src); it.hasNext();) {
            const QString id = it.next().captured(1);
            if (!commands.find(id)) problems << p.id + ": unknown command " + id;
        }
        html[p.id] = toHtml(expand(src, commands));
        if (html[p.id].size() < 500) problems << p.id + ": page is missing or nearly empty";
        if (html[p.id].contains("{{") || html[p.id].contains(QRegularExpression("\\{(key|note|ins|vol|fx):"))) problems << p.id + ": a {...} mark was not replaced";
    }
    static const QRegularExpression link("<a href=\"([^\"]*)\"");
    for (const auto &page : html)
        for (auto it = link.globalMatch(page.second); it.hasNext();) {
            const QString target = it.next().captured(1), id = target.section('#', 0, 0), anchor = target.section('#', 1);
            if (target.startsWith("http")) continue;
            if (!html.count(id)) problems << page.first + ": link to missing page " + target;
            else if (!anchor.isEmpty() && !html[id].contains("<a name=\"" + anchor + "\"")) problems << page.first + ": link to missing heading " + target;
        }
    return problems;
}

// ================================================================= window ===

ManualWindow::ManualWindow(Commands *commands, QWidget *parent) : QDialog(parent), m_commands(commands)
{
    setWindowTitle("Lavender Tracker manual");
    setWindowFlags(Qt::Window);                // may stay open beside the main window
    resize(980, 660);
    auto *row = new QHBoxLayout(this);
    auto *left = new QVBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Search the manual");
    m_search->setClearButtonEnabled(true);
    m_contents = new QListWidget(this);
    m_contents->setFixedWidth(250);
    m_search->setFixedWidth(250);
    m_contents->setWordWrap(true);
    left->addWidget(m_search);
    left->addWidget(m_contents, 1);
    auto *back = new QPushButton("Back", this);
    back->setIcon(makeIcon("left"));
    back->setAutoDefault(false);
    left->addWidget(back);
    row->addLayout(left);
    m_view = new QTextBrowser(this);
    m_view->setOpenLinks(false);
    m_view->document()->setDocumentMargin(18);
    row->addWidget(m_view, 1);
    Help::describe(m_search, "Search the manual", "Shows only the pages that contain what you type.");
    Help::describe(back, "Back", "Returns to the page you were reading before.");
    Help::describe(m_contents, "Contents", "The pages of the manual, in a good order for reading.");
    connect(m_contents, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *it) { if (it) openPage(it->data(Qt::UserRole).toString()); });
    connect(m_search, &QLineEdit::textChanged, this, &ManualWindow::search);
    connect(m_view, &QTextBrowser::anchorClicked, this, [this](const QUrl &u) { openPage(u.toString()); });
    connect(back, &QPushButton::clicked, this, [this] {
        if (m_history.size() < 2) return;
        m_history.pop_back();
        const QString page = m_history.back();
        m_history.pop_back();
        openPage(page);
    });
    connect(commands, &Commands::keysChanged, this, &ManualWindow::render);
    search({});
    openPage("start");
}

void ManualWindow::render()
{
    if (!m_page.isEmpty()) m_view->setHtml(Manual::html(m_page, *m_commands));
}

void ManualWindow::openPage(const QString &link)
{
    const QString id = link.section('#', 0, 0), anchor = link.section('#', 1);
    if (Manual::title(id).isEmpty()) return;
    if (id != m_page) {
        m_page = id;
        render();
    }
    if (m_history.empty() || m_history.back() != link) m_history.push_back(link);
    const QSignalBlocker b(m_contents);
    for (int i = 0; i < m_contents->count(); ++i)
        if (m_contents->item(i)->data(Qt::UserRole).toString() == id) m_contents->setCurrentRow(i);
    if (!anchor.isEmpty()) m_view->scrollToAnchor(anchor);
    else m_view->moveCursor(QTextCursor::Start);
    if (!m_search->text().isEmpty()) m_view->find(m_search->text());
}

void ManualWindow::search(const QString &text)
{
    const QSignalBlocker b(m_contents);
    m_contents->clear();
    int number = 0;
    for (const ManualPage &p : Manual::pages()) {
        ++number;
        if (!text.isEmpty() && !p.title.contains(text, Qt::CaseInsensitive) && !Manual::plainText(p.id, *m_commands).contains(text, Qt::CaseInsensitive)) continue;
        auto *it = new QListWidgetItem(QString("%1. %2").arg(number).arg(p.title), m_contents);
        it->setData(Qt::UserRole, p.id);
        if (p.id == m_page) m_contents->setCurrentItem(it);
    }
}
