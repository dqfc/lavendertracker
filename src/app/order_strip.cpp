#include "order_strip.h"

#include "help.h"
#include "session.h"
#include "theme.h"

#include <QApplication>
#include <QHelpEvent>
#include <QInputDialog>
#include <QMenu>
#include <QPainter>
#include <QToolTip>
#include <algorithm>

OrderStrip::OrderStrip(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(session, &Session::songChanged, this, [this](unsigned) { showCurrent(); update(); });
    connect(session, &Session::placeChanged, this, [this] { showCurrent(); update(); });
}

QRect OrderStrip::blockRect(int i) const { return {kGap + i * (kBlockW + kGap) - m_scroll, 4, kBlockW, kHeight - 8}; }

int OrderStrip::blockAt(const QPoint &p) const
{
    for (int i = 0; i < int(m_session->song().orders.size()); ++i)
        if (blockRect(i).contains(p)) return i;
    return -1;
}

void OrderStrip::scrollTo(int x)
{
    const int total = kGap + int(m_session->song().orders.size()) * (kBlockW + kGap);
    m_scroll = std::clamp(x, 0, std::max(0, total - width()));
    update();
}

void OrderStrip::showCurrent()
{
    const QRect r = blockRect(m_session->order());
    if (r.left() < 0) scrollTo(m_scroll + r.left() - kGap);
    else if (r.right() > width()) scrollTo(m_scroll + r.right() - width() + kGap);
    else scrollTo(m_scroll);
}

void OrderStrip::setPlayOrder(int order)
{
    if (order == m_playOrder) return;
    m_playOrder = order;
    update();
}

void OrderStrip::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    const Song &song = m_session->song();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), t.window);
    QFont bold = font();
    bold.setBold(true);
    QFont small = font();
    small.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.5));
    for (int i = 0; i < int(song.orders.size()); ++i) {
        const QRect r = blockRect(i);
        if (r.right() < 0 || r.left() > width()) continue;
        const int number = song.orders[size_t(i)];
        const Pattern *pat = song.pattern(number);
        const bool current = i == m_session->order();
        const QColor chip = pat ? Theme::chip(number) : t.dim;
        p.setPen(QPen(current ? t.accent : t.line, current ? 2 : 1));
        p.setBrush(i == m_playOrder ? t.playing : current ? t.raised : t.panel);
        p.drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 6, 6);
        p.setPen(Qt::NoPen);
        p.setBrush(chip);
        p.drawRoundedRect(QRectF(r.left() + 5, r.top() + 6, 4, r.height() - 12), 2, 2);
        const QRect text = r.adjusted(15, 5, -7, -5);
        p.setFont(bold);
        p.setPen(t.text);
        const QString name = !pat ? (number == kOrderEnd ? "End of song" : "(skipped)") : pat->name.isEmpty() ? QString("Pattern %1").arg(number) : pat->name;
        p.drawText(text, Qt::AlignTop | Qt::AlignLeft, p.fontMetrics().elidedText(name, Qt::ElideRight, text.width()));
        p.setFont(small);
        p.setPen(t.dim);
        const int uses = pat ? song.usesOfPattern(number) : 0;
        QString below = pat ? QString("no. %1").arg(number) : QString();
        if (uses > 1) below += QString::fromUtf8(" · used %1×").arg(uses);
        p.drawText(text, Qt::AlignBottom | Qt::AlignLeft, below);
        p.drawText(text, Qt::AlignTop | Qt::AlignRight, QString());
        if (i == m_dropAt) p.fillRect(r.left() - kGap + 1, 4, 3, kHeight - 8, t.accent);
    }
    if (m_dropAt == int(song.orders.size())) p.fillRect(blockRect(m_dropAt).left() - kGap + 1, 4, 3, kHeight - 8, t.accent);
}

// ================================================================ actions ===

static int insertPosition(const Session *s) { return std::min(s->order() + 1, int(s->song().orders.size())); }

void OrderStrip::addNewPattern()
{
    const Song &song = m_session->song();
    if (int(song.patterns.size()) >= kMaxPatterns || int(song.orders.size()) >= kMaxOrders) {
        emit message(QString("The song is full: it can hold %1 patterns.").arg(kMaxPatterns));
        return;
    }
    const int at = insertPosition(m_session), rows = song.pattern(m_session->pattern())->rows();
    m_session->edit("Add pattern", ChangedPatterns | ChangedOrders, [&](Song &s) {
        s.orders.insert(s.orders.begin() + at, uint8_t(s.addPattern(rows)));
    });
    m_session->goToOrder(at);
    emit message("Added an empty pattern after this one.");
}

void OrderStrip::duplicatePattern()
{
    const Song &song = m_session->song();
    if (int(song.patterns.size()) >= kMaxPatterns || int(song.orders.size()) >= kMaxOrders) return;
    const int at = insertPosition(m_session), from = m_session->pattern();
    m_session->edit("Copy pattern", ChangedPatterns | ChangedOrders, [&](Song &s) {
        auto copy = std::make_shared<Pattern>(*s.patterns[size_t(from)]);
        if (!copy->name.isEmpty()) copy->name += " (copy)";
        s.patterns.push_back(copy);
        s.orders.insert(s.orders.begin() + at, uint8_t(s.patterns.size() - 1));
    });
    m_session->goToOrder(at);
    emit message("Made a separate copy. Changing it leaves the original alone.");
}

void OrderStrip::repeatPattern()
{
    if (int(m_session->song().orders.size()) >= kMaxOrders) return;
    const int at = insertPosition(m_session), number = m_session->pattern();
    m_session->edit("Repeat pattern", ChangedOrders, [&](Song &s) { s.orders.insert(s.orders.begin() + at, uint8_t(number)); });
    m_session->goToOrder(at);
    emit message("The same pattern now plays once more. Changing its notes changes every place it is used.");
}

void OrderStrip::removeBlock()
{
    if (m_session->song().orders.size() <= 1) { emit message("A song needs at least one block, so the last one cannot be removed."); return; }
    const int at = m_session->order();
    m_session->edit("Remove from song order", ChangedOrders, [&](Song &s) { s.orders.erase(s.orders.begin() + at); });
    m_session->goToOrder(std::min(at, int(m_session->song().orders.size()) - 1));
    emit message("Removed from the song order. The pattern's notes are kept; right-click a block to use them again.");
}

void OrderStrip::changePattern(int delta)
{
    const Song &song = m_session->song();
    const int at = m_session->order(), count = int(song.patterns.size());
    const int now = song.pattern(song.orders[size_t(at)]) ? song.orders[size_t(at)] : 0;
    m_session->edit("Choose pattern", ChangedOrders, [&](Song &s) { s.orders[size_t(at)] = uint8_t((now + delta + count) % count); });
    m_session->goToOrder(at);
}

void OrderStrip::moveBlock(int delta)
{
    const int from = m_session->order(), to = from + delta;
    if (to < 0 || to >= int(m_session->song().orders.size())) return;
    m_session->edit("Move block", ChangedOrders, [&](Song &s) { std::swap(s.orders[size_t(from)], s.orders[size_t(to)]); });
    m_session->goToOrder(to);
}

void OrderStrip::renamePattern()
{
    const int number = m_session->pattern();
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Name this pattern", "A name such as \"Verse\" or \"Chorus\" makes the song easier to follow:",
                                               QLineEdit::Normal, m_session->song().pattern(number)->name, &ok);
    if (ok) m_session->edit("Rename pattern", ChangedPatterns, [&](Song &s) { s.editPattern(number).name = name.trimmed(); });
}

void OrderStrip::resizePattern()
{
    const int number = m_session->pattern();
    const Pattern &p = *m_session->song().pattern(number);
    const Song &song = m_session->song();
    bool ok = false;
    const int rows = QInputDialog::getInt(this, "Pattern length",
        QString("How many rows should this pattern have?\n\n%1 rows are one bar, so 64 rows are usually four bars.\nMaking it shorter removes the notes at the end.").arg(song.rowsPerBar),
        p.rows(), 1, kMaxRows, song.rowsPerBeat, &ok);
    if (ok && rows != p.rows())
        m_session->edit("Change pattern length", ChangedPatterns, [&](Song &s) { s.editPattern(number).resize(rows, s.numChannels()); });
}

// ================================================================== mouse ===

void OrderStrip::mousePressEvent(QMouseEvent *e)
{
    const int i = blockAt(e->pos());
    if (i < 0) return;
    m_session->goToOrder(i);
    if (e->button() == Qt::LeftButton) { m_pressed = i; m_pressPos = e->pos(); }
}

void OrderStrip::mouseMoveEvent(QMouseEvent *e)
{
    if (m_pressed < 0 || (e->pos() - m_pressPos).manhattanLength() < QApplication::startDragDistance()) return;
    const int slot = std::clamp((e->pos().x() + m_scroll + kBlockW / 2) / (kBlockW + kGap), 0, int(m_session->song().orders.size()));
    if (slot != m_dropAt) { m_dropAt = slot; update(); }
}

void OrderStrip::mouseReleaseEvent(QMouseEvent *)
{
    const int from = m_pressed, slot = m_dropAt;
    m_pressed = m_dropAt = -1;
    update();
    if (from < 0 || slot < 0 || slot == from || slot == from + 1) return;
    const int to = slot > from ? slot - 1 : slot;
    m_session->edit("Move block", ChangedOrders, [&](Song &s) {
        const uint8_t v = s.orders[size_t(from)];
        s.orders.erase(s.orders.begin() + from);
        s.orders.insert(s.orders.begin() + to, v);
    });
    m_session->goToOrder(to);
}

void OrderStrip::mouseDoubleClickEvent(QMouseEvent *e)
{
    m_pressed = -1;
    if (blockAt(e->pos()) >= 0) renamePattern();
}

void OrderStrip::wheelEvent(QWheelEvent *e)
{
    const QPoint d = e->angleDelta();
    scrollTo(m_scroll - (std::abs(d.x()) > std::abs(d.y()) ? d.x() : d.y()));
}

void OrderStrip::contextMenuEvent(QContextMenuEvent *e)
{
    if (blockAt(e->pos()) < 0 && e->reason() == QContextMenuEvent::Mouse) return;
    QMenu m(this);
    m.setToolTipsVisible(true);
    m.addAction("Rename...", this, &OrderStrip::renamePattern);
    m.addAction("Change length...", this, &OrderStrip::resizePattern);
    m.addSeparator();
    m.addAction("Add an empty pattern after this", this, &OrderStrip::addNewPattern);
    m.addAction("Copy this pattern", this, &OrderStrip::duplicatePattern);
    m.addAction("Play this pattern once more", this, &OrderStrip::repeatPattern);
    QMenu *use = m.addMenu("Use another pattern here");
    const Song &song = m_session->song();
    const int at = m_session->order();
    for (int i = 0; i < int(song.patterns.size()); ++i) {
        const QString name = song.patterns[size_t(i)]->name;
        use->addAction(QString("%1  %2").arg(i).arg(name.isEmpty() ? "Pattern" : name), this, [this, i, at] {
            m_session->edit("Choose pattern", ChangedOrders, [&](Song &s) { s.orders[size_t(at)] = uint8_t(i); });
            m_session->goToOrder(at);
        });
    }
    m.addSeparator();
    m.addAction("Remove from the song", this, &OrderStrip::removeBlock);
    m.exec(e->globalPos());
}

bool OrderStrip::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const int i = blockAt(he->pos());
        if (i < 0) return QWidget::event(e);
        const Song &song = m_session->song();
        const int number = song.orders[size_t(i)];
        const Pattern *pat = song.pattern(number);
        QString text = pat ? QString("Position %1 of the song plays pattern %2 (%3 rows). ").arg(i).arg(number).arg(pat->rows()) : QString("A marker left by another tracker. ");
        const int uses = song.usesOfPattern(number);
        if (pat && uses > 1) text += QString("It is used in %1 places, and changing its notes changes all of them. ").arg(uses);
        text += "Click to open it, drag to move it, double-click to rename it.";
        QToolTip::showText(he->globalPos(), Help::tooltipHtml(pat && !pat->name.isEmpty() ? pat->name : QString("Position %1").arg(i), text, {}), this, blockRect(i));
        return true;
    }
    return QWidget::event(e);
}
