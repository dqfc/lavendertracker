#include "helper_panel.h"

#include "../core/effects.h"
#include "commands.h"
#include "pattern_view.h"
#include "session.h"
#include "theme.h"

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

static QFrame *card(QWidget *parent, QVBoxLayout *&inside)
{
    auto *f = new QFrame(parent);
    f->setProperty("card", true);
    inside = new QVBoxLayout(f);
    inside->setContentsMargins(12, 10, 12, 10);
    inside->setSpacing(6);
    return f;
}

HelperPanel::HelperPanel(Session *session, Commands *commands, PatternView *view, QWidget *parent)
    : QWidget(parent), m_session(session), m_commands(commands), m_view(view)
{
    setMinimumWidth(265);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);       // a click in here must not take the keys away from the pattern
    m_scroll = scroll;
    outer->addWidget(scroll);
    auto *inner = new QWidget(scroll);
    m_box = new QVBoxLayout(inner);
    m_box->setContentsMargins(8, 8, 8, 8);
    m_box->setSpacing(8);
    scroll->setWidget(inner);

    const auto label = [](QWidget *p) {
        auto *l = new QLabel(p);
        l->setWordWrap(true);
        l->setTextFormat(Qt::RichText);
        l->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
        return l;
    };
    QVBoxLayout *in = nullptr;
    m_cellCard = card(inner, in);
    m_place = label(m_cellCard);
    m_place->setProperty("dim", true);
    m_cell = label(m_cellCard);
    m_choose = new QPushButton("Choose an effect...", m_cellCard);
    m_choose->setFocusPolicy(Qt::NoFocus);
    in->addWidget(m_place);
    in->addWidget(m_cell);
    in->addWidget(m_choose);
    m_box->addWidget(m_cellCard);

    QFrame *topic = card(inner, in);
    m_topicTitle = label(topic);
    m_topicText = label(topic);
    m_more = new QPushButton("Read more in the manual", topic);
    m_more->setFocusPolicy(Qt::NoFocus);
    in->addWidget(m_topicTitle);
    in->addWidget(m_topicText);
    in->addWidget(m_more);
    m_box->addWidget(topic);

    QFrame *keys = card(inner, in);
    m_keys = label(keys);
    in->addWidget(m_keys);
    m_box->addWidget(keys);
    m_box->addStretch(1);

    Help::describe(m_choose, "Choose an effect", "Opens a list of all effects with explanations and sliders, so that you never have to work out the codes yourself.", "choose-effect", "effects");
    Help::describe(m_more, "Read more", "Opens the manual at the page about this.", "manual");
    connect(m_choose, &QPushButton::clicked, this, &HelperPanel::chooseEffectRequested);
    connect(m_more, &QPushButton::clicked, this, [this] { emit manualRequested(m_page); });
    connect(view, &PatternView::cursorMoved, this, &HelperPanel::showCell);
    connect(session, &Session::songChanged, this, &HelperPanel::showCell);
    connect(session, &Session::placeChanged, this, &HelperPanel::showCell);
    connect(commands, &Commands::keysChanged, this, &HelperPanel::showKeys);
    connect(Help::instance(), &Help::hovered, this, &HelperPanel::showTopic);
    showCell();
    showTopic({});
    showKeys();
}

void HelperPanel::setTopCard(QWidget *w)
{
    m_box->insertWidget(0, w);
}

void HelperPanel::scrollToTop() { m_scroll->verticalScrollBar()->setValue(0); }

void HelperPanel::setPatternVisible(bool on)
{
    m_cellCard->setVisible(on);
    showKeys();
}

void HelperPanel::showCell()
{
    const Theme &t = Theme::current();
    const Song &song = m_session->song();
    const Cell &c = m_view->cellUnderCursor();
    const int row = m_view->row(), ch = m_view->channel();
    const QString name = song.channels[size_t(ch)].name;
    const int bar = row / song.rowsPerBar, beat = row % song.rowsPerBar / song.rowsPerBeat;
    m_place->setText(QString("UNDER THE CURSOR<br>Row %1 (bar %2, beat %3), channel %4%5").arg(row).arg(bar + 1).arg(beat + 1).arg(ch + 1)
                         .arg(name.isEmpty() ? QString() : ", " + name.toHtmlEscaped()));
    QString html;
    if (m_view->hasSelection()) html += QString("<p>%1</p>").arg(span(t.accent, "Selected: " + m_view->selectionText(), true));
    if (c.isEmpty()) {
        html += "<p>This cell is empty, so whatever is playing in this channel carries on.</p>";
        switch (m_view->field()) {
        case NoteField: html += QString("<p>Press a piano key such as %1 to write a note here.</p>").arg(span(t.note, "Z", true)); break;
        case InstrumentField: html += "<p>This column holds the " + span(t.instrument, "instrument number", true) + ". It is filled in for you when you type a note.</p>"; break;
        case VolumeField: html += "<p>This column holds the " + span(t.volume, "volume", true) + ", from 00 (silent) to 64 (full). Just type a number.</p>"; break;
        default: html += "<p>This column holds an " + span(t.effect, "effect", true) + ": something that happens to the sound, such as a slide or a wobble.</p>"; break;
        }
    } else {
        const auto part = [&](const QColor &color, const QString &code, const QString &title, const QString &text, bool active) {
            html += QString("<p style=\"margin-top:6px;margin-bottom:0;\"><span style=\"font-family:" + monoCss() + ";\">%1</span>&nbsp; %2<br>%3</p>")
                        .arg(span(color, code.toHtmlEscaped(), true), active ? "<b>" + title + "</b>" : span(t.dim, title), text.toHtmlEscaped());
        };
        const Field f = m_view->field();
        if (c.note) part(t.note, noteName(c.note), "Note", describeNote(c.note), f == NoteField);
        if (c.instr) {
            const Instrument *ins = song.instrument(c.instr);
            part(t.instrument, QString::number(c.instr).rightJustified(2, '0'), "Instrument",
                 !ins ? QString("There is no instrument %1, so nothing will be heard.").arg(c.instr) : "Played by \"" + (ins->name.isEmpty() ? QString("(no name)") : ins->name) + "\".", f == InstrumentField);
        }
        if (c.volCmd != VolCmd::None) part(t.volume, QChar(volCmdLetter(c.volCmd)) + QString::number(c.vol).rightJustified(2, '0'), "Volume column", describeVolume(c.volCmd, c.vol, song.speed), f == VolumeField);
        if (c.effect) {
            const EffectInfo *info = findEffect(c.effectLetter(), c.param);
            part(t.effect, effectCode(c.effectLetter(), c.param), info ? info->name : QString("Effect"), describeEffect(c.effectLetter(), c.param, song.speed), f >= EffectField_);
        }
    }
    m_cell->setText(html);
    m_choose->setText(c.effect ? "Change the effect..." : "Choose an effect...");
}

void HelperPanel::showTopic(const Help::Topic &topic)
{
    const Theme &t = Theme::current();
    m_page = topic.page.isEmpty() ? QString("start") : topic.page;
    if (topic.title.isEmpty()) {
        m_topicTitle->setText(span(t.accent, "What is this?", true));
        m_topicText->setText("Point at any button, column or setting and it is explained here.");
        m_more->setText("Open the manual");
        return;
    }
    m_topicTitle->setText(span(t.accent, topic.title.toHtmlEscaped(), true) + (topic.keys.isEmpty() ? QString() : "&nbsp; " + span(t.dim, "[" + topic.keys.toHtmlEscaped() + "]")));
    m_topicText->setText(topic.text.toHtmlEscaped());
    m_more->setText(topic.page.isEmpty() ? "Open the manual" : "Read more in the manual");
}

void HelperPanel::showKeys()
{
    const Theme &t = Theme::current();
    QString html = span(t.accent, "Handy keys", true) + "<table cellspacing=\"0\" cellpadding=\"2\">";
    const bool pattern = m_cellCard->isVisibleTo(this);
    const QStringList ids = pattern ? QStringList{"play-pattern", "play-song", "play-cursor", "note-off", "clear", "erase-back", "octave-down", "octave-up", "choose-effect", "undo", "find"}
                                    : QStringList{"play-pattern", "play-song", "page-pattern", "page-sound", "page-instrument", "page-mixer", "undo", "find"};
    for (const QString &id : ids) {
        const Command *c = m_commands->find(id);
        if (!c || c->keys.isEmpty()) continue;
        QString name = c->name;
        if (name.endsWith("...")) name.chop(3);
        html += QString("<tr><td style=\"padding-right:10px;white-space:nowrap;\">%1</td><td>%2</td></tr>").arg(span(t.text, m_commands->keyText(id).toHtmlEscaped(), true), span(t.dim, name.toHtmlEscaped()));
    }
    m_keys->setText(html + "</table>");
}
