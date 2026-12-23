#include "tutorial.h"

#include "help.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>
#include <cmath>

Spotlight::Spotlight(QWidget *window) : QWidget(window)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    hide();
}

void Spotlight::setTarget(const QRect &r)
{
    if (r.isEmpty()) { hide(); return; }
    setGeometry(r.adjusted(-6, -6, 6, 6));
    m_phase += 0.35;
    if (!isVisible()) show();
    raise();
    update();
}

void Spotlight::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor c = Theme::current().warn;
    c.setAlpha(int(150 + 100 * std::sin(m_phase)));
    p.setPen(QPen(c, 3));
    p.drawRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 7, 7);
}

Tutorial::Tutorial(QWidget *window, QWidget *parent) : QFrame(parent), m_spotlight(new Spotlight(window))
{
    QFrame::setProperty("card", true);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(12, 10, 12, 10);
    box->setSpacing(8);
    const auto label = [&] {
        auto *l = new QLabel(this);
        l->setWordWrap(true);
        l->setTextFormat(Qt::RichText);
        box->addWidget(l);
        return l;
    };
    m_title = label();
    m_text = label();
    m_state = label();
    auto *row = new QHBoxLayout;
    m_end = new QPushButton("End tour", this);
    m_back = new QPushButton("Back", this);
    m_next = new QPushButton("Next", this);
    for (QPushButton *b : {m_end, m_back, m_next}) { b->setFocusPolicy(Qt::NoFocus); row->addWidget(b); }
    box->addLayout(row);
    Help::describe(m_end, "End the tour", "You can start it again at any time from the Help menu.");
    Help::describe(m_back, "Previous step", "Goes back one step.");
    Help::describe(m_next, "Next step", "Goes on, whether or not you did this step.");
    connect(m_end, &QPushButton::clicked, this, &Tutorial::stop);
    connect(m_back, &QPushButton::clicked, this, [this] { show(m_index - 1); });
    connect(m_next, &QPushButton::clicked, this, [this] { show(m_index + 1); });
    m_timer = new QTimer(this);
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &Tutorial::poll);
    hide();
}

void Tutorial::start() { QFrame::show(); m_timer->start(); show(0); }

void Tutorial::stop()
{
    m_index = -1;
    m_timer->stop();
    m_spotlight->hide();
    hide();
    emit finished();
}

void Tutorial::show(int index)
{
    if (index < 0) return;
    if (index >= int(m_steps.size())) { stop(); return; }
    m_index = index;
    m_doneFor = 0;
    const TutorialStep &s = m_steps[size_t(index)];
    const Theme &t = Theme::current();
    m_title->setText(span(t.dim, QString("GUIDED TOUR, STEP %1 OF %2").arg(index + 1).arg(m_steps.size())) + "<br>" + span(t.accent, s.title, true));
    m_text->setText(s.text);
    m_state->setVisible(bool(s.done));
    m_state->setText(span(t.dim, "Waiting for you to try it..."));
    m_back->setEnabled(index > 0);
    m_next->setText(index + 1 == int(m_steps.size()) ? "Finish" : s.done ? "Skip" : "Next");
    emit stepShown();
    poll();
}

void Tutorial::poll()
{
    if (m_index < 0) return;
    const TutorialStep &s = m_steps[size_t(m_index)];
    m_spotlight->setTarget(s.where ? s.where() : QRect());
    if (!s.done || !s.done()) return;
    // Show the tick for a moment before moving on.
    if (m_doneFor++ == 0) {
        m_state->setText(span(Theme::current().good, QString::fromUtf8("✓ Well done!"), true));
        m_next->setText("Next");
    } else if (m_doneFor > m_pause) {
        show(m_index + 1);
    }
}
