#include "pattern_view.h"

#include "../core/effects.h"
#include "commands.h"
#include "help.h"
#include "piano_keys.h"
#include "session.h"
#include "theme.h"

#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QScrollBar>
#include <QSettings>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

static constexpr int kDefaultFontSize = 11;

PatternView::PatternView(Session *session, Commands *commands, QWidget *parent)
    : QAbstractScrollArea(parent), m_session(session), m_commands(commands)
{
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(true);
    setAttribute(Qt::WA_InputMethodEnabled, false);
    m_font = monoFont();
    m_font.setPointSize(QSettings().value("patternFontSize", kDefaultFontSize).toInt());
    updateMetrics();

    connect(session, &Session::songChanged, this, [this](unsigned) {
        const Pattern &p = pattern();
        m_row = std::min(m_row, p.rows() - 1);
        m_col = std::min(m_col, p.channels() * kFields - 1);
        m_anchorRow = std::min(m_anchorRow, p.rows() - 1);
        m_anchorCol = std::min(m_anchorCol, p.channels() * kFields - 1);
        updateScrollBars();
        viewport()->update();
        emit cursorMoved();
    });
    connect(session, &Session::placeChanged, this, [this] {
        m_selecting = false;
        m_row = std::min(m_row, pattern().rows() - 1);
        updateScrollBars();
        ensureCursorVisible();
        m_session->setCursor(m_row, channel());
        viewport()->update();
        emit cursorMoved();
    });
    connect(session, &Session::cursorRequested, this, [this](int row, int ch) { setCursor(row, ch, field()); });
    connect(session, &Session::settingsChanged, viewport(), QOverload<>::of(&QWidget::update));
    connect(session, &Session::instrumentChanged, this, &PatternView::cursorMoved);
}

const Pattern &PatternView::pattern() const { return *m_session->song().pattern(m_session->pattern()); }

const Cell &PatternView::cellUnderCursor() const { return pattern().at(m_row, channel()); }

// ================================================================ layout ===

void PatternView::updateMetrics()
{
    const QFontMetrics fm(m_font);
    m_charW = fm.horizontalAdvance('0');
    m_rowH = fm.height() + 1;
    m_header = m_rowH * 2 + 10;
    m_gutter = m_charW * 3 + 14;
    // "C-5 01 v64 D04" with a little air between the parts.
    const int gap = std::max(4, m_charW / 2 + 1);
    const int chars[kFields] = {3, 2, 3, 1, 2};
    int x = gap + 2;
    for (int f = 0; f < kFields; ++f) {
        m_fieldX[f] = x;
        m_fieldW[f] = chars[f] * m_charW;
        x += m_fieldW[f] + (f == EffectField_ ? 0 : gap);
    }
    m_channelW = x + 3;
    updateScrollBars();
}

int PatternView::visibleRows() const { return std::max(1, (viewport()->height() - m_header) / m_rowH); }

void PatternView::updateScrollBars()
{
    const int rows = pattern().rows();
    // Allow scrolling a little past both ends, so that the first and last rows
    // can also be in the middle while the song plays.
    verticalScrollBar()->setPageStep(visibleRows());
    verticalScrollBar()->setRange(0, std::max(0, rows - visibleRows() / 2));
    horizontalScrollBar()->setPageStep(viewport()->width() - m_gutter);
    horizontalScrollBar()->setSingleStep(m_channelW);
    horizontalScrollBar()->setRange(0, std::max(0, pattern().channels() * m_channelW - (viewport()->width() - m_gutter)));
}

void PatternView::resizeEvent(QResizeEvent *)
{
    updateScrollBars();
    ensureCursorVisible();
}

void PatternView::scrollContentsBy(int, int)
{
    if (!m_following) m_top = verticalScrollBar()->value();
    m_scrollX = horizontalScrollBar()->value();
    viewport()->update();
}

void PatternView::ensureCursorVisible()
{
    if (!m_following) {
        const int margin = std::min(4, visibleRows() / 4);
        int top = m_top;
        if (m_row < top + margin) top = m_row - margin;
        if (m_row > top + visibleRows() - 1 - margin) top = m_row - visibleRows() + 1 + margin;
        verticalScrollBar()->setValue(top);
        m_top = verticalScrollBar()->value();
    }
    const int x = channel() * m_channelW, view = viewport()->width() - m_gutter;
    if (x < m_scrollX) horizontalScrollBar()->setValue(x);
    else if (x + m_channelW > m_scrollX + view) horizontalScrollBar()->setValue(x + m_channelW - view);
}

void PatternView::zoom(int delta)
{
    m_font.setPointSize(delta ? std::clamp(m_font.pointSize() + delta, 7, 28) : kDefaultFontSize);
    QSettings().setValue("patternFontSize", m_font.pointSize());
    updateMetrics();
    ensureCursorVisible();
    viewport()->update();
}

QRect PatternView::cellRect(int row, int channel) const
{
    return {channelX(channel), rowY(row), m_channelW, m_rowH};
}

QRect PatternView::soloRect(int ch) const { return {channelX(ch + 1) - m_rowH - 3, 3, m_rowH, m_rowH}; }
QRect PatternView::muteRect(int ch) const { return soloRect(ch).translated(-m_rowH - 2, 0); }

PatternView::Hit PatternView::hitTest(const QPoint &pos) const
{
    Hit h;
    if (pos.x() < m_gutter) return h;
    const int x = pos.x() - m_gutter + m_scrollX;
    const int ch = x / m_channelW;
    if (ch >= pattern().channels()) return h;
    int f = 0;
    const int inside = x - ch * m_channelW;
    for (int i = 1; i < kFields; ++i)
        if (inside >= m_fieldX[i] - 2) f = i;
    h.col = ch * kFields + f;
    if (pos.y() < m_header) {
        h.where = muteRect(ch).contains(pos) ? Hit::Mute : soloRect(ch).contains(pos) ? Hit::Solo : Hit::Name;
        return h;
    }
    h.row = m_top + (pos.y() - m_header) / m_rowH;
    if (h.row >= 0 && h.row < pattern().rows()) h.where = Hit::Cells;
    return h;
}

// ============================================================== painting ===

void PatternView::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    const Song &song = m_session->song();
    const Pattern &pat = pattern();
    QPainter p(viewport());
    p.setFont(m_font);
    const int w = viewport()->width(), h = viewport()->height();
    p.fillRect(0, 0, w, h, t.panel);

    const int ascent = QFontMetrics(m_font).ascent();
    const int firstCh = m_scrollX / m_channelW;
    const int lastCh = std::min(pat.channels() - 1, (m_scrollX + w - m_gutter) / m_channelW);
    const int right = std::min(w, channelX(pat.channels()));
    const Block sel = block();
    const bool focus = hasFocus();

    QColor faint = t.dim;
    faint.setAlpha(75);
    const auto mixedWith = [](QColor c, int alpha) { c.setAlpha(alpha); return c; };

    for (int row = std::max(0, m_top); row < pat.rows(); ++row) {
        const int y = rowY(row);
        if (y >= h) break;
        const bool bar = row % song.rowsPerBar == 0, beat = row % song.rowsPerBeat == 0;
        QColor back = bar ? t.rowBar : beat ? t.rowBeat : t.rowPlain;
        if (row == m_playRow) back = t.playing;
        p.fillRect(0, y, right, m_rowH, back);
        if (row == m_row) p.fillRect(0, y, right, m_rowH, mixedWith(t.accent, 34));
        p.setPen(row == m_row ? t.accent : beat ? t.text : t.dim);
        p.drawText(QRect(0, y, m_gutter - 8, m_rowH), Qt::AlignRight | Qt::AlignVCenter, QString::number(row));
    }

    // The channels scroll sideways, but never over the row numbers.
    const QRect channels(m_gutter - 1, 0, w - m_gutter + 1, h);
    p.setClipRect(channels);
    for (int row = std::max(0, m_top); row < pat.rows(); ++row) {
        const int y = rowY(row);
        if (y >= h) break;
        for (int ch = firstCh; ch <= lastCh; ++ch) {
            const Cell &c = pat.at(row, ch);
            const int x = channelX(ch);
            if (m_selecting && row >= sel.row0 && row <= sel.row1) {
                const int c0 = std::max(sel.col0, ch * kFields), c1 = std::min(sel.col1, ch * kFields + kFields - 1);
                if (c0 <= c1) {
                    const int f0 = c0 % kFields, f1 = c1 % kFields;
                    const int x0 = f0 == 0 ? 0 : m_fieldX[f0] - 2, x1 = f1 == kFields - 1 ? m_channelW : m_fieldX[f1] + m_fieldW[f1] + 2;
                    p.fillRect(x + x0, y, x1 - x0, m_rowH, t.selection);
                }
            }
            const bool muted = song.channels[size_t(ch)].muted;
            const int cursorField = row == m_row && ch == channel() ? int(field()) : -1;
            if (cursorField >= 0) {
                const QRect r(x + m_fieldX[cursorField] - 2, y, m_fieldW[cursorField] + 4, m_rowH);
                QColor cc = m_session->writeMode() ? t.cursor : t.dim;
                if (focus) p.fillRect(r, cc);
                else { p.setPen(cc); p.drawRect(r.adjusted(0, 0, -1, -1)); }
            }
            const auto put = [&](Field f, const QString &text, const QColor &color, bool set) {
                QColor col = set ? color : faint;
                if (set && muted) col.setAlpha(90);
                if (f == cursorField && focus) col = t.accentText;
                p.setPen(col);
                p.drawText(x + m_fieldX[f], y + ascent, text);
            };
            const QString dots = QStringLiteral("···");
            put(NoteField, c.note ? noteName(c.note) : dots, t.note, c.note);
            put(InstrumentField, c.instr ? QString::number(c.instr).rightJustified(2, '0') : dots.left(2), t.instrument, c.instr);
            const bool vol = c.volCmd != VolCmd::None;
            put(VolumeField, vol ? QChar(volCmdLetter(c.volCmd)) + QString::number(c.vol).rightJustified(2, '0') : dots, t.volume, vol);
            put(EffectField_, c.effect ? QString(QChar(c.effectLetter())) : dots.left(1), t.effect, c.effect);
            put(ParamField, c.effect ? effectCode('X', c.param).mid(1) : dots.left(2), t.effect, c.effect);
        }
    }
    p.setPen(t.line);
    const int bottom = std::min(h, rowY(pat.rows()));
    for (int ch = firstCh; ch <= lastCh + 1; ++ch) p.drawLine(channelX(ch) - 1, 0, channelX(ch) - 1, bottom);

    // --- header, drawn last so that rows scroll underneath it ---
    p.setClipping(false);
    p.fillRect(0, 0, w, m_header, t.panel);
    p.setClipRect(channels);
    QFont small = font();
    small.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.5));
    for (int ch = firstCh; ch <= lastCh; ++ch) {
        const ChannelInfo &info = song.channels[size_t(ch)];
        const int x = channelX(ch);
        p.setPen(t.line);
        p.drawLine(x - 1, 0, x - 1, m_header);
        const QRect mute = muteRect(ch), solo = soloRect(ch);
        bool isSolo = !info.muted && song.numChannels() > 1;
        for (int i = 0; i < song.numChannels(); ++i)
            if (i != ch && !song.channels[size_t(i)].muted) isSolo = false;
        p.setFont(small);
        const auto button = [&](const QRect &r, const QString &s, bool on, const QColor &color) {
            p.setPen(on ? color : t.line);
            p.setBrush(on ? color : Qt::transparent);
            p.setRenderHint(QPainter::Antialiasing);
            p.drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), 3, 3);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setPen(on ? t.window : t.dim);
            p.drawText(r, Qt::AlignCenter, s);
        };
        button(mute, "M", info.muted, t.bad);
        button(solo, "S", isSolo, t.warn);

        QFont bold = font();
        bold.setBold(ch == channel());
        p.setFont(bold);
        p.setPen(info.muted ? t.dim : t.text);
        const QRect nameBox(x + m_fieldX[0], 3, mute.left() - x - m_fieldX[0] - 4, m_rowH);
        const QString name = QString("%1 %2").arg(ch + 1).arg(info.name);
        p.drawText(nameBox, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(name, Qt::ElideRight, nameBox.width()));

        // Captions in the colours of the columns below them.
        p.setFont(small);
        const auto caption = [&](Field from, const QString &s, const QColor &color) {
            p.setPen(mixedWith(color, 210));
            p.drawText(QRect(x + m_fieldX[from], m_rowH + 5, m_channelW, m_rowH - 2), Qt::AlignLeft | Qt::AlignVCenter, s);
        };
        caption(NoteField, "Note", t.note);
        caption(InstrumentField, "In", t.instrument);
        caption(VolumeField, "Vol", t.volume);
        caption(EffectField_, "Fx", t.effect);

        // Level meter.
        const int y = m_header - 4, full = m_channelW - 8;
        p.fillRect(x + 3, y, full, 3, t.line);
        const float level = ch < int(m_levels.size()) ? m_levels[size_t(ch)] : 0;
        if (level > 0.003f) p.fillRect(x + 3, y, int(full * std::min(1.0f, std::sqrt(level))), 3, level > 1.2f ? t.warn : t.accent);
    }
    p.setClipping(false);
    p.setPen(t.line);
    p.drawLine(m_gutter - 1, 0, m_gutter - 1, bottom);
    p.drawLine(0, m_header - 1, w, m_header - 1);
    p.setFont(small);
    p.setPen(t.dim);
    p.drawText(QRect(0, m_rowH + 5, m_gutter - 8, m_rowH - 2), Qt::AlignRight | Qt::AlignVCenter, "Row");

    if (!m_session->writeMode()) {
        const QString note = QString("Practice mode: notes are played but not written. %1 to write.").arg(m_commands->keyText("write-mode"));
        p.setFont(font());
        const int tw = p.fontMetrics().horizontalAdvance(note) + 24;
        const QRect r((w - tw) / 2, h - 34, tw, 26);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(t.warn);
        p.setBrush(t.raised);
        p.drawRoundedRect(r, 6, 6);
        p.setPen(t.text);
        p.drawText(r, Qt::AlignCenter, note);
    }
}

void PatternView::setPlayRow(int row)
{
    if (row == m_playRow) return;
    m_playRow = row;
    if (m_following && row >= 0) {
        m_top = row - visibleRows() / 2;
        QSignalBlocker block(verticalScrollBar());
        verticalScrollBar()->setValue(std::max(0, m_top));
    }
    viewport()->update();
}

void PatternView::setFollowing(bool on)
{
    if (m_following == on) return;
    m_following = on;
    if (!on) {
        verticalScrollBar()->setValue(std::max(0, m_top));
        m_top = verticalScrollBar()->value();
        if (m_playRow < 0) ensureCursorVisible();
    }
    viewport()->update();
}

void PatternView::setLevels(const std::vector<float> &levels)
{
    if (levels == m_levels) return;
    m_levels = levels;
    viewport()->update(0, m_header - 5, viewport()->width(), 5);
}

// ============================================================== the cursor ===

void PatternView::setCursor(int row, int channel, Field f, bool extend)
{
    if (extend && !m_selecting) {
        m_anchorRow = m_row;
        m_anchorCol = m_col;
        m_selecting = true;
    } else if (!extend) {
        m_selecting = false;
    }
    m_row = std::clamp(row, 0, pattern().rows() - 1);
    m_col = std::clamp(channel, 0, pattern().channels() - 1) * kFields + f;
    m_effectJustTyped = false;
    ensureCursorVisible();
    viewport()->update();
    m_session->setCursor(m_row, this->channel());
    emit cursorMoved();
}

void PatternView::moveRows(int delta, bool extend)
{
    emit userMoved();
    const Field f = m_effectJustTyped ? EffectField_ : field();
    const int rows = pattern().rows();
    int row = m_row + delta;
    if (std::abs(delta) == 1 && !extend) row = (row + rows) % rows;   // wrap round
    setCursor(row, channel(), f, extend);
}

void PatternView::moveFields(int delta, bool extend)
{
    emit userMoved();
    const int count = pattern().channels() * kFields;
    int col = m_col + delta;
    col = extend ? std::clamp(col, 0, count - 1) : (col + count) % count;
    setCursor(m_row, col / kFields, Field(col % kFields), extend);
}

void PatternView::moveChannels(int delta)
{
    emit userMoved();
    const int n = pattern().channels();
    setCursor(m_row, (channel() + delta + n) % n, field());
}

void PatternView::moveToRow(int row, bool extend)
{
    emit userMoved();
    setCursor(row, channel(), field(), extend);
}

void PatternView::advance()
{
    if (m_session->step() == 0) return;
    const int rows = pattern().rows();
    setCursor((m_row + m_session->step()) % rows, channel(), field());
}

void PatternView::clearSelection()
{
    m_selecting = false;
    viewport()->update();
    emit cursorMoved();
}

void PatternView::setBlockSelection(int row0, int col0, int row1, int col1)
{
    m_anchorRow = row0;
    m_anchorCol = col0;
    m_row = row1;
    m_col = col1;
    m_selecting = true;
    viewport()->update();
    emit cursorMoved();
}

void PatternView::selectAll()
{
    const int last = pattern().rows() - 1, ch = channel();
    const Block b = block();
    const bool channelDone = m_selecting && b.row0 == 0 && b.row1 == last && b.col0 % kFields == 0 && b.col1 % kFields == kFields - 1;
    // The cursor goes to the top, where whatever comes next usually starts.
    if (channelDone) setBlockSelection(last, pattern().channels() * kFields - 1, 0, 0);
    else setBlockSelection(last, ch * kFields + kFields - 1, 0, ch * kFields);
    ensureCursorVisible();
}

PatternView::Block PatternView::block() const
{
    if (!m_selecting) return {m_row, m_row, m_col, m_col};
    return {std::min(m_row, m_anchorRow), std::max(m_row, m_anchorRow), std::min(m_col, m_anchorCol), std::max(m_col, m_anchorCol)};
}

QString PatternView::selectionText() const
{
    if (!m_selecting) return {};
    const Block b = block();
    const int rows = b.row1 - b.row0 + 1, chans = b.col1 / kFields - b.col0 / kFields + 1;
    return QString("%1 row%2, %3 channel%4").arg(rows).arg(rows == 1 ? "" : "s").arg(chans).arg(chans == 1 ? "" : "s");
}

// =============================================================== editing ===

void PatternView::edit(const QString &what, const std::function<void(Pattern &)> &f, const QString &mergeKey)
{
    const int index = m_session->pattern();
    m_session->edit(what, ChangedPatterns, [&](Song &s) { f(s.editPattern(index)); }, mergeKey);
}

bool PatternView::canWrite()
{
    if (m_session->writeMode()) return true;
    emit message(QString("Practice mode is on, so nothing was changed. Press %1 to write again.").arg(m_commands->keyText("write-mode")));
    return false;
}

bool PatternView::needsSelection(const QString &what)
{
    if (m_selecting && m_row != m_anchorRow) return true;
    emit message(QString("%1 needs a selection of several rows. Hold Shift and press the arrow keys, or drag with the mouse.").arg(what));
    return false;
}

static void clearField(Cell &c, int f)
{
    switch (f) {
    case NoteField: c.note = kNoteNone; break;
    case InstrumentField: c.instr = 0; break;
    case VolumeField: c.volCmd = VolCmd::None; c.vol = 0; break;
    default: c.effect = 0; c.param = 0; break;
    }
}

void PatternView::clearCells()
{
    if (!canWrite()) return;
    const Block b = block();
    const bool single = !m_selecting;
    edit(single ? "Clear" : "Clear selection", [&](Pattern &p) {
        for (int r = b.row0; r <= b.row1; ++r)
            for (int c = b.col0; c <= b.col1; ++c) {
                Cell &cell = p.at(r, c / kFields);
                clearField(cell, c % kFields);
                // A note's instrument and volume are of no use without it.
                if (single && c % kFields == NoteField) { clearField(cell, InstrumentField); clearField(cell, VolumeField); }
            }
    });
    if (single) advance();
}

void PatternView::eraseBack()
{
    if (m_selecting) { clearCells(); return; }
    if (!canWrite()) return;
    const int back = std::max(1, m_session->step());
    if (m_row - back < 0) return;
    setCursor(m_row - back, channel(), field());
    edit("Erase", [&](Pattern &p) {
        Cell &c = p.at(m_row, channel());
        if (field() == NoteField) { clearField(c, NoteField); clearField(c, InstrumentField); clearField(c, VolumeField); }
        else clearField(c, field());
    });
}

void PatternView::insertRow(bool all)
{
    if (!canWrite()) return;
    edit(all ? "Insert row" : "Push notes down", [&](Pattern &p) {
        for (int ch = all ? 0 : channel(); ch <= (all ? p.channels() - 1 : channel()); ++ch) {
            for (int r = p.rows() - 1; r > m_row; --r) p.at(r, ch) = p.at(r - 1, ch);
            p.at(m_row, ch) = Cell{};
        }
    });
}

void PatternView::removeRow(bool all)
{
    if (!canWrite()) return;
    edit(all ? "Remove row" : "Pull notes up", [&](Pattern &p) {
        for (int ch = all ? 0 : channel(); ch <= (all ? p.channels() - 1 : channel()); ++ch) {
            for (int r = m_row; r < p.rows() - 1; ++r) p.at(r, ch) = p.at(r + 1, ch);
            p.at(p.rows() - 1, ch) = Cell{};
        }
    });
}

void PatternView::insertSpecialNote(int note)
{
    if (!canWrite()) return;
    const int row = liveRow() >= 0 ? liveRow() : m_row;
    edit("Enter " + noteName(note), [&](Pattern &p) {
        Cell &c = p.at(row, channel());
        c.note = uint8_t(note);
        c.instr = 0;
        clearField(c, VolumeField);
    });
    if (liveRow() < 0) advance();
}

// --- the clipboard uses the same text format as OpenMPT, so that patterns can
// be copied between the two programs, or pasted into a chat or forum ---

void PatternView::copy()
{
    const Block b = block();
    QString text = "ModPlug Tracker  IT\r\n";
    const int ch0 = b.col0 / kFields, ch1 = b.col1 / kFields;
    for (int r = b.row0; r <= b.row1; ++r) {
        for (int ch = ch0; ch <= ch1; ++ch) {
            const Cell &c = pattern().at(r, ch);
            const auto in = [&](int f) { const int col = ch * kFields + f; return !m_selecting || (col >= b.col0 && col <= b.col1); };
            text += '|';
            text += in(NoteField) ? noteName(c.note) : "   ";
            text += in(InstrumentField) ? (c.instr ? QString::number(c.instr).rightJustified(2, '0') : "..") : "  ";
            text += in(VolumeField) ? (c.volCmd != VolCmd::None ? QChar(volCmdLetter(c.volCmd)) + QString::number(c.vol).rightJustified(2, '0') : "...") : "   ";
            text += in(EffectField_) || in(ParamField) ? effectCode(c.effectLetter(), c.param) : "   ";
        }
        text += "\r\n";
    }
    QApplication::clipboard()->setText(text);
    emit message(m_selecting ? QString("Copied %1.").arg(selectionText()) : QString("Copied this cell."));
}

void PatternView::cut()
{
    if (!canWrite()) return;
    copy();
    clearCells();
}

void PatternView::paste(bool onlyEmpty)
{
    if (!canWrite()) return;
    const QStringList lines = QApplication::clipboard()->text().split('\n');
    std::vector<QStringList> rows;
    for (const QString &line : lines)
        if (line.startsWith('|')) rows.push_back(QString(line).remove('\r').mid(1).split('|'));
    if (rows.empty()) {
        emit message("There are no notes on the clipboard. Select some and copy them first.");
        return;
    }
    const int row0 = m_selecting ? block().row0 : m_row, ch0 = m_selecting ? block().col0 / kFields : channel();
    int lastRow = row0, lastCh = ch0;
    bool cutOff = false;
    edit(onlyEmpty ? "Paste into gaps" : "Paste", [&](Pattern &p) {
        for (size_t i = 0; i < rows.size(); ++i)
            for (int k = 0; k < rows[i].size(); ++k) {
                const int r = row0 + int(i), ch = ch0 + k;
                if (!p.contains(r, ch)) { cutOff = true; continue; }
                lastRow = std::max(lastRow, r);
                lastCh = std::max(lastCh, ch);
                const QString t = rows[i][k].leftJustified(11, ' ');
                Cell &c = p.at(r, ch);
                const QString note = t.mid(0, 3), ins = t.mid(3, 2), vol = t.mid(5, 3), fx = t.mid(8, 3);
                const bool noteFree = !c.note && !c.instr;
                if (note != "   " && (!onlyEmpty || (noteFree && note != "..."))) c.note = uint8_t(std::max(0, noteFromName(note)));
                if (ins != "  " && (!onlyEmpty || (noteFree && ins != ".."))) c.instr = uint8_t(std::min(ins.toInt(), kMaxInstruments));
                if (vol != "   " && (!onlyEmpty || c.volCmd == VolCmd::None)) {
                    c.volCmd = volCmdFromLetter(vol[0].toLatin1());
                    c.vol = uint8_t(std::min(vol.mid(1).toInt(), volCmdMax(c.volCmd)));
                    if (c.volCmd == VolCmd::None) c.vol = 0;
                }
                if (fx != "   " && (!onlyEmpty || !c.effect)) {
                    const char letter = fx[0].toUpper().toLatin1();
                    bool ok = false;
                    const int param = fx.mid(1).toInt(&ok, 16);
                    c.setEffect(letter >= 'A' && letter <= 'Z' && ok ? letter : 0, letter >= 'A' && letter <= 'Z' && ok ? param : 0);
                }
            }
    });
    const int f = field();
    setCursor(std::min(lastRow + 1, pattern().rows() - 1), ch0, Field(f));
    if (cutOff) emit message("Some of it did not fit into the pattern and was left out.");
}

void PatternView::duplicateSelection()
{
    if (!canWrite()) return;
    const Block b = block();
    const int rows = b.row1 - b.row0 + 1;
    if (b.row1 + 1 >= pattern().rows()) { emit message("There is no room below to duplicate into."); return; }
    edit("Duplicate below", [&](Pattern &p) {
        for (int r = b.row0; r <= b.row1 && r + rows < p.rows(); ++r)
            for (int c = b.col0; c <= b.col1; ++c) {
                if (!m_selecting && c % kFields != b.col0 % kFields) continue;
                const Cell &from = p.at(r, c / kFields);
                Cell &to = p.at(r + rows, c / kFields);
                if (!m_selecting) { to = from; continue; }
                switch (c % kFields) {
                case NoteField: to.note = from.note; break;
                case InstrumentField: to.instr = from.instr; break;
                case VolumeField: to.volCmd = from.volCmd; to.vol = from.vol; break;
                default: to.effect = from.effect; to.param = from.param; break;
                }
            }
    });
    if (m_selecting) setBlockSelection(b.row0 + rows, b.col0, std::min(b.row1 + rows, pattern().rows() - 1), b.col1);
    else setCursor(m_row + 1, channel(), field());
}

void PatternView::nudge(int dir, bool big)
{
    if (!canWrite()) return;
    const Block b = block();
    // With several columns selected, change the most musical one: notes if any
    // are selected, else volumes, else effect values.
    int kind = ParamField;
    for (int c = b.col0; c <= b.col1; ++c) {
        const int f = c % kFields;
        if (f == NoteField) { kind = NoteField; break; }
        if (f == VolumeField) kind = VolumeField;
        if (f == InstrumentField && kind == ParamField) kind = InstrumentField;
    }
    if (kind == InstrumentField && b.col1 > b.col0 && b.col1 % kFields >= VolumeField) kind = VolumeField;
    int changed = 0;
    edit(kind == NoteField ? "Transpose" : "Change value", [&](Pattern &p) {
        for (int r = b.row0; r <= b.row1; ++r)
            for (int ch = b.col0 / kFields; ch <= b.col1 / kFields; ++ch) {
                Cell &c = p.at(r, ch);
                if (kind == NoteField && isRealNote(c.note)) c.note = uint8_t(std::clamp<int>(c.note + dir * (big ? 12 : 1), kNoteMin, kNoteMax));
                else if (kind == InstrumentField && c.instr) c.instr = uint8_t(std::clamp(c.instr + dir * (big ? 10 : 1), 1, kMaxInstruments));
                else if (kind == VolumeField && c.volCmd != VolCmd::None) c.vol = uint8_t(std::clamp(c.vol + dir * (big ? 8 : 1), 0, volCmdMax(c.volCmd)));
                else if (kind == ParamField && c.effect) c.param = uint8_t(std::clamp(c.param + dir * (big ? 16 : 1), 0, 255));
                else continue;
                ++changed;
            }
    }, QString("nudge%1.%2.%3").arg(b.row0).arg(b.col0).arg(kind));
    if (!changed) { emit message("There is nothing here to raise or lower."); return; }
    if (kind == NoteField && !m_selecting && isRealNote(cellUnderCursor().note)) {
        // Let the new pitch be heard.
        m_session->noteOn(0x20000, cellUnderCursor().note, cellUnderCursor().instr ? cellUnderCursor().instr : m_session->instrument());
        m_session->noteOff(0x20000);
    }
}

void PatternView::interpolate()
{
    if (!canWrite() || !needsSelection("Filling in between")) return;
    const Block b = block();
    int filled = 0;
    edit("Fill in between", [&](Pattern &p) {
        const double span = b.row1 - b.row0;
        for (int ch = b.col0 / kFields; ch <= b.col1 / kFields; ++ch) {
            const auto selected = [&](int f) { const int c = ch * kFields + f; return c >= b.col0 && c <= b.col1; };
            const Cell first = p.at(b.row0, ch), last = p.at(b.row1, ch);
            const bool vol = selected(VolumeField) && first.volCmd != VolCmd::None && first.volCmd == last.volCmd;
            const bool fx = (selected(EffectField_) || selected(ParamField)) && first.effect && first.effect == last.effect;
            for (int r = b.row0 + 1; r < b.row1; ++r) {
                const double t = (r - b.row0) / span;
                Cell &c = p.at(r, ch);
                if (vol) { c.volCmd = first.volCmd; c.vol = uint8_t(std::lround(first.vol + (last.vol - first.vol) * t)); ++filled; }
                if (fx) { c.effect = first.effect; c.param = uint8_t(std::lround(first.param + (last.param - first.param) * t)); ++filled; }
            }
        }
    });
    if (!filled) emit message("To fill in between, the first and last selected rows must both have a volume, or both the same effect letter.");
}

void PatternView::applyInstrument()
{
    if (!canWrite()) return;
    const Block b = block();
    const int ins = m_session->instrument();
    if (!ins) return;
    edit("Change instrument", [&](Pattern &p) {
        for (int r = b.row0; r <= b.row1; ++r)
            for (int ch = b.col0 / kFields; ch <= b.col1 / kFields; ++ch)
                if (isRealNote(p.at(r, ch).note)) p.at(r, ch).instr = uint8_t(ins);
    });
}

// The loudness a note has now, whether or not its volume column says so.
static int effectiveVolume(const Song &song, const Cell &c, int lastInstrument)
{
    if (c.volCmd == VolCmd::Volume) return c.vol;
    const Instrument *ins = song.instrument(c.instr ? c.instr : lastInstrument);
    if (!ins || !isRealNote(c.note)) return 64;
    const size_t s = ins->keymap[size_t(c.note - 1)].sample;
    return s < ins->samples.size() ? ins->samples[s].volume : 64;
}

void PatternView::humanize()
{
    if (!canWrite() || !needsSelection("Humanizing")) return;
    const Block b = block();
    const Song &song = m_session->song();
    edit("Humanize volumes", [&](Pattern &p) {
        for (int ch = b.col0 / kFields; ch <= b.col1 / kFields; ++ch)
            for (int r = b.row0; r <= b.row1; ++r) {
                Cell &c = p.at(r, ch);
                if (!isRealNote(c.note) || (c.volCmd != VolCmd::None && c.volCmd != VolCmd::Volume)) continue;
                const int v = effectiveVolume(song, c, m_session->instrument());
                const int spread = std::max(2, v / 6);
                c.volCmd = VolCmd::Volume;
                c.vol = uint8_t(std::clamp(v - spread + int(QRandomGenerator::global()->bounded(2 * spread + 1)), 1, 64));
            }
    });
}

void PatternView::scaleVolumes(int percent)
{
    if (!canWrite()) return;
    const Block b = block();
    const Song &song = m_session->song();
    edit(QString("Volumes to %1%").arg(percent), [&](Pattern &p) {
        for (int ch = b.col0 / kFields; ch <= b.col1 / kFields; ++ch)
            for (int r = b.row0; r <= b.row1; ++r) {
                Cell &c = p.at(r, ch);
                if (c.volCmd != VolCmd::Volume && !(c.volCmd == VolCmd::None && isRealNote(c.note))) continue;
                c.vol = uint8_t(std::clamp(int(std::lround(effectiveVolume(song, c, m_session->instrument()) * percent / 100.0)), 0, 64));
                c.volCmd = VolCmd::Volume;
            }
    });
}

void PatternView::stretch(bool longer)
{
    if (!canWrite() || !needsSelection(longer ? "Spreading out" : "Squeezing together")) return;
    const Block b = block();
    edit(longer ? "Half speed" : "Double speed", [&](Pattern &p) {
        const int rows = b.row1 - b.row0 + 1;
        for (int ch = b.col0 / kFields; ch <= b.col1 / kFields; ++ch) {
            std::vector<Cell> old;
            for (int r = 0; r < rows; ++r) old.push_back(p.at(b.row0 + r, ch));
            for (int r = 0; r < rows; ++r) {
                Cell &c = p.at(b.row0 + r, ch);
                if (longer) c = r % 2 ? Cell{} : old[size_t(r / 2)];
                else c = r * 2 < rows ? old[size_t(r * 2)] : Cell{};
            }
        }
    });
}

void PatternView::repeatEvery(int rows)
{
    if (!canWrite()) return;
    const Cell c = cellUnderCursor();
    if (c.isEmpty()) { emit message("This cell is empty. Put the cursor on the note you want to repeat."); return; }
    edit(QString("Repeat every %1 rows").arg(rows), [&](Pattern &p) {
        for (int r = m_row + rows; r < p.rows(); r += rows) p.at(r, channel()) = c;
    });
    emit message(QString("Repeated every %1 rows down to the end of the pattern.").arg(rows));
}

void PatternView::addEcho(int delayRows, int percent)
{
    if (!canWrite()) return;
    const int from = channel(), to = from + 1;
    if (to >= pattern().channels()) { emit message("The echo goes into the channel to the right, but there is none. Add a channel first."); return; }
    const Block b = m_selecting ? block() : Block{0, pattern().rows() - 1, 0, 0};
    const Song &song = m_session->song();
    int skipped = 0;
    edit("Add echo", [&](Pattern &p) {
        int lastInstrument = m_session->instrument();
        for (int r = b.row0; r <= b.row1; ++r) {
            const Cell c = p.at(r, from);
            if (c.instr) lastInstrument = c.instr;
            if (c.isEmpty() || r + delayRows >= p.rows()) continue;
            Cell &e = p.at(r + delayRows, to);
            if (!e.isEmpty()) { ++skipped; continue; }
            e = c;
            if (isRealNote(c.note) || c.volCmd == VolCmd::Volume) {
                e.vol = uint8_t(std::lround(effectiveVolume(song, c, lastInstrument) * percent / 100.0));
                e.volCmd = VolCmd::Volume;
            }
        }
    });
    emit message(skipped ? QString("Echo written to channel %1. %2 rows were left alone because they were not empty.").arg(to + 1).arg(skipped)
                         : QString("Echo written to channel %1.").arg(to + 1));
}

void PatternView::insertChord(const std::vector<int> &intervals, bool asArpeggio)
{
    if (!canWrite()) return;
    Cell root = cellUnderCursor();
    if (!isRealNote(root.note)) {
        root = Cell{};
        root.note = uint8_t(std::min(120, m_session->octave() * 12 + 1));
    }
    if (!root.instr) root.instr = uint8_t(m_session->instrument());
    bool fits = true;
    edit("Insert chord", [&](Pattern &p) {
        if (asArpeggio) {
            Cell &c = p.at(m_row, channel());
            c = root;
            const int a = intervals.size() > 1 ? intervals[1] : 0, b = intervals.size() > 2 ? intervals[2] : 0;
            c.setEffect('J', std::min(a, 15) << 4 | std::min(b, 15));
            return;
        }
        for (size_t i = 0; i < intervals.size(); ++i) {
            const int ch = channel() + int(i);
            if (ch >= p.channels()) { fits = false; break; }
            Cell &c = p.at(m_row, ch);
            c.note = uint8_t(std::min<int>(root.note + intervals[i], kNoteMax));
            c.instr = root.instr;
            if (root.volCmd == VolCmd::Volume) { c.volCmd = root.volCmd; c.vol = root.vol; }
        }
    });
    if (!fits) emit message("There were not enough channels to the right for the whole chord.");
}

void PatternView::setEffect(char letter, int param)
{
    if (!canWrite()) return;
    const Block b = block();
    edit("Set effect " + effectCode(letter, param), [&](Pattern &p) {
        for (int r = b.row0; r <= b.row1; ++r) p.at(r, channel()).setEffect(letter, param);
    });
}

void PatternView::setVolume(VolCmd cmd, int value)
{
    if (!canWrite()) return;
    const Block b = block();
    edit("Set volume column", [&](Pattern &p) {
        for (int r = b.row0; r <= b.row1; ++r) {
            p.at(r, channel()).volCmd = cmd;
            p.at(r, channel()).vol = uint8_t(cmd == VolCmd::None ? 0 : std::min(value, volCmdMax(cmd)));
        }
    });
}

// ============================================================== keyboard ===

// Some layouts have symbols on the number row; what counts is the key.
static QKeySequence plainKey(const QKeyEvent *e)
{
    int key = e->key();
    if (e->nativeScanCode() >= 10 && e->nativeScanCode() <= 19 && (key < Qt::Key_0 || key > Qt::Key_9)) {
        const int digit = int(e->nativeScanCode()) - 9;    // evdev: "1" is 10
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
        key = Qt::Key_0 + digit % 10;
#else
        Q_UNUSED(digit);
#endif
    }
    if (key == Qt::Key_Exclam) key = Qt::Key_1;
    return QKeySequence(int(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier)) | key);
}

bool PatternView::wantsKey(const QKeyEvent *e) const
{
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    // A key the user (or the classic key set) gave to a pattern command.
    if (!m_commands->commandFor(Scope::Pattern, plainKey(e)).isEmpty()) return false;
    if (field() == NoteField) return PianoKeys::offsetFor(e) >= 0 || !m_commands->commandFor(Scope::NoteColumn, plainKey(e)).isEmpty();
    const QString text = e->text();
    if (text.size() != 1) return false;
    const QChar c = text[0].toUpper();
    const bool digit = c >= '0' && c <= '9';
    switch (field()) {
    case InstrumentField: return digit;
    case VolumeField: return digit || c == 'V' || c == 'P' || (c >= 'A' && c <= 'H');
    case EffectField_: return c >= 'A' && c <= 'Z';
    default: return digit || (c >= 'A' && c <= 'F');
    }
}

bool PatternView::event(QEvent *e)
{
    // Claim the keys that enter data, before they can trigger a shortcut.
    if (e->type() == QEvent::ShortcutOverride && wantsKey(static_cast<QKeyEvent *>(e))) {
        e->accept();
        return true;
    }
    return QAbstractScrollArea::event(e);
}

int PatternView::liveRow() const { return m_following && m_playRow >= 0 ? m_playRow : -1; }

void PatternView::keyPressEvent(QKeyEvent *e)
{
    if (!wantsKey(e)) { e->ignore(); return; }
    e->accept();
    if (field() == NoteField) typeNote(e);
    else if (canWrite()) typeData(e);
}

bool PatternView::typeNote(QKeyEvent *e)
{
    const QString command = m_commands->commandFor(Scope::NoteColumn, plainKey(e));
    if (!command.isEmpty()) {
        if (!e->isAutoRepeat() || m_session->step() > 0) m_commands->action(command)->trigger();
        return true;
    }
    if (e->isAutoRepeat()) return true;
    const int note = PianoKeys::noteFor(e, m_session->octave());
    if (!note) return true;
    m_session->noteOn(PianoKeys::keyId(e), note);
    if (!m_session->writeMode()) return true;
    if (!m_session->instrument()) {
        emit message("There is no instrument yet, so the note makes no sound. Add one in the list on the left.");
    }
    const int live = liveRow(), row = live >= 0 ? live : m_row;
    edit("Enter note " + noteName(note), [&](Pattern &p) {
        Cell &c = p.at(row, channel());
        c.note = uint8_t(note);
        c.instr = uint8_t(m_session->instrument());
    });
    if (live < 0) advance();
    return true;
}

bool PatternView::typeData(QKeyEvent *e)
{
    const QChar ch = e->text()[0].toUpper();
    const bool digit = ch.isDigit();
    const int value = digit ? ch.digitValue() : ch.toLatin1() - 'A' + 10;
    const QString key = QString("type%1.%2.%3").arg(m_session->pattern()).arg(m_row).arg(m_col);
    // Digits push in from the right: typing 4 then 8 gives 04, then 48.
    switch (field()) {
    case InstrumentField:
        edit("Enter instrument", [&](Pattern &p) {
            Cell &c = p.at(m_row, channel());
            c.instr = uint8_t((c.instr % 10) * 10 + value);
        }, key);
        if (cellUnderCursor().instr && m_session->song().instrument(cellUnderCursor().instr)) m_session->setInstrument(cellUnderCursor().instr);
        break;
    case VolumeField:
        edit("Enter volume", [&](Pattern &p) {
            Cell &c = p.at(m_row, channel());
            if (!digit) {
                c.volCmd = volCmdFromLetter(ch.toLower().toLatin1());
                c.vol = uint8_t(std::min<int>(c.vol, volCmdMax(c.volCmd)));
                return;
            }
            if (c.volCmd == VolCmd::None) { c.volCmd = VolCmd::Volume; c.vol = 0; }
            const int next = (c.vol % 10) * 10 + value;
            c.vol = uint8_t(next <= volCmdMax(c.volCmd) ? next : value);
        }, key);
        break;
    case EffectField_:
        edit("Enter effect", [&](Pattern &p) {
            Cell &c = p.at(m_row, channel());
            c.effect = uint8_t(ch.toLatin1() - 'A' + 1);
        }, key);
        // Move on to the number, so that "D04" can simply be typed.
        setCursor(m_row, channel(), ParamField);
        m_effectJustTyped = true;
        break;
    default:
        if (!cellUnderCursor().effect) {
            emit message("Type the effect's letter first, one place to the left. Press Enter for a list of effects.");
            return true;
        }
        {
            const bool back = m_effectJustTyped;
            edit("Enter effect value", [&](Pattern &p) {
                Cell &c = p.at(m_row, channel());
                c.param = uint8_t(c.param << 4 | value);
            }, key);
            m_effectJustTyped = back;
        }
        break;
    }
    return true;
}

void PatternView::keyReleaseEvent(QKeyEvent *e)
{
    if (!e->isAutoRepeat()) m_session->noteOff(PianoKeys::keyId(e));
}

void PatternView::focusInEvent(QFocusEvent *e) { QAbstractScrollArea::focusInEvent(e); viewport()->update(); }

void PatternView::focusOutEvent(QFocusEvent *e)
{
    m_session->allNotesOff();
    viewport()->update();
    QAbstractScrollArea::focusOutEvent(e);
}

// ================================================================= mouse ===

void PatternView::mousePressEvent(QMouseEvent *e)
{
    const Hit h = hitTest(e->pos());
    if (e->button() != Qt::LeftButton) {
        // Right click: move there first, unless it is inside the selection.
        if (h.where == Hit::Cells) {
            const Block b = block();
            const bool inside = m_selecting && h.row >= b.row0 && h.row <= b.row1 && h.col >= b.col0 && h.col <= b.col1;
            if (!inside) { emit userMoved(); setCursor(h.row, h.col / kFields, Field(h.col % kFields)); }
        } else if (h.where != Hit::Nothing) {
            setCursor(m_row, h.col / kFields, field());
        }
        return;
    }
    switch (h.where) {
    case Hit::Mute: toggleMute(h.col / kFields); break;
    case Hit::Solo: toggleSolo(h.col / kFields); break;
    case Hit::Name: setCursor(m_row, h.col / kFields, field()); break;
    case Hit::Cells:
        emit userMoved();
        setCursor(h.row, h.col / kFields, Field(h.col % kFields), e->modifiers() & Qt::ShiftModifier);
        m_dragging = true;
        break;
    default: break;
    }
}

void PatternView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging) return;
    QPoint pos = e->pos();
    pos.setX(std::clamp(pos.x(), m_gutter, std::max(m_gutter, channelX(pattern().channels()) - 1)));
    Hit h = hitTest({pos.x(), std::max(pos.y(), m_header)});
    h.row = std::clamp(m_top + (pos.y() - m_header) / m_rowH, 0, pattern().rows() - 1);
    if (h.row == m_row && h.col == m_col) return;
    setCursor(h.row, h.col / kFields, Field(h.col % kFields), true);
}

void PatternView::mouseReleaseEvent(QMouseEvent *) { m_dragging = false; }

void PatternView::mouseDoubleClickEvent(QMouseEvent *e)
{
    const Hit h = hitTest(e->pos());
    if (h.where == Hit::Name) emit renameChannelRequested(h.col / kFields);
    else if (h.where == Hit::Cells && h.col % kFields >= VolumeField) emit chooserRequested();
    else mousePressEvent(e);
}

void PatternView::wheelEvent(QWheelEvent *e)
{
    const int d = e->angleDelta().y();
    if (e->modifiers() & Qt::ControlModifier) { if (d) zoom(d > 0 ? 1 : -1); return; }
    if (m_following && m_playRow >= 0) emit userMoved();
    if (e->modifiers() & Qt::ShiftModifier) horizontalScrollBar()->setValue(horizontalScrollBar()->value() - (d > 0 ? 1 : -1) * m_channelW);
    else if (d) verticalScrollBar()->setValue(verticalScrollBar()->value() - d / 40);
    if (e->angleDelta().x()) horizontalScrollBar()->setValue(horizontalScrollBar()->value() - e->angleDelta().x());
}

void PatternView::contextMenuEvent(QContextMenuEvent *e)
{
    if (e->reason() == QContextMenuEvent::Keyboard)
        emit menuRequested(viewport()->mapToGlobal(cellRect(m_row, channel()).bottomLeft()));
    else
        emit menuRequested(e->globalPos());
}

void PatternView::toggleMute(int ch)
{
    m_session->tweak(ChangedSettings, [ch](Song &s) { s.channels[size_t(ch)].muted = !s.channels[size_t(ch)].muted; });
}

void PatternView::toggleSolo(int ch)
{
    m_session->tweak(ChangedSettings, [ch](Song &s) {
        bool alone = !s.channels[size_t(ch)].muted;
        for (size_t i = 0; i < s.channels.size(); ++i)
            if (int(i) != ch && !s.channels[i].muted) alone = false;
        for (size_t i = 0; i < s.channels.size(); ++i) s.channels[i].muted = alone ? false : int(i) != ch;
    });
}

QString PatternView::tooltipFor(const Hit &h) const
{
    const Song &song = m_session->song();
    const int ch = h.col / kFields;
    switch (h.where) {
    case Hit::Mute: return Help::tooltipHtml("Mute", "Silences this channel. Click again to bring it back.", m_commands->keyText("mute"));
    case Hit::Solo: return Help::tooltipHtml("Solo", "Plays only this channel and silences all others. Click again to hear everything.", m_commands->keyText("solo"));
    case Hit::Name:
        return Help::tooltipHtml(QString("Channel %1").arg(ch + 1), "Each channel plays one note at a time. Double-click to give it a name. "
                                 "The bar below shows how loud it is right now.", {});
    case Hit::Cells: break;
    default: return {};
    }
    const Cell &c = pattern().at(h.row, ch);
    QString title, text;
    switch (h.col % kFields) {
    case NoteField: title = c.note ? "Note " + noteName(c.note) : "Note"; text = describeNote(c.note); break;
    case InstrumentField: {
        const Instrument *ins = song.instrument(c.instr);
        title = "Instrument";
        text = !c.instr ? "None given: the channel keeps using its last instrument."
             : ins ? QString("Number %1: %2").arg(c.instr).arg(ins->name.isEmpty() ? "(no name)" : ins->name) : QString("Number %1 does not exist.").arg(c.instr);
        break;
    }
    case VolumeField: title = "Volume column"; text = describeVolume(c.volCmd, c.vol, song.speed); break;
    default: {
        const EffectInfo *info = c.effect ? findEffect(c.effectLetter(), c.param) : nullptr;
        title = c.effect ? QString("Effect %1: %2").arg(effectCode(c.effectLetter(), c.param), info ? info->name : QString("unknown")) : QString("Effect");
        text = c.effect ? describeEffect(c.effectLetter(), c.param, song.speed) : "None. Double-click to choose one from a list.";
        break;
    }
    }
    return Help::tooltipHtml(title, text, {});
}

bool PatternView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const Hit h = hitTest(he->pos());
        const QString tip = tooltipFor(h);
        if (tip.isEmpty()) { QToolTip::hideText(); return true; }
        const QRect area = h.where == Hit::Cells ? QRect(channelX(h.col / kFields) + m_fieldX[h.col % kFields], rowY(h.row), m_fieldW[h.col % kFields], m_rowH) : QRect(he->pos(), QSize(4, 4));
        QToolTip::showText(he->globalPos(), tip, viewport(), area);
        return true;
    }
    return QAbstractScrollArea::viewportEvent(e);
}
