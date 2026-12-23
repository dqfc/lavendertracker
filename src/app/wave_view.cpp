#include "sound_page.h"
#include "theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

static constexpr int kRuler = 18;

WaveView::WaveView(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(140);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void WaveView::setSample(const Sample &s)
{
    const bool other = s.data != m_sample.data && s.frames() != m_sample.frames();
    m_sample = s;
    if (other) {
        m_selA = m_selB = 0;
        showAll();
    }
    update();
}

void WaveView::setPlayPositions(double frame)
{
    if (frame == m_play) return;
    m_play = frame;
    update();
}

void WaveView::setDrawing(bool on)
{
    m_drawing = on;
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
}

void WaveView::fit()
{
    const double most = std::max(1.0, double(m_sample.frames()) / std::max(1, width()));
    m_fpp = std::clamp(m_fpp, std::min(0.02, most), most);
    if (m_sample.frames() < width()) m_fpp = std::min(m_fpp, double(std::max(1, m_sample.frames())) / std::max(1, width()));
    m_first = std::clamp(m_first, 0.0, std::max(0.0, m_sample.frames() - width() * m_fpp));
}

void WaveView::showAll()
{
    m_fpp = double(std::max(1, m_sample.frames())) / std::max(1, width());
    m_first = 0;
    fit();
    m_all = true;
    update();
    emit viewChanged();
}

void WaveView::showSelection()
{
    if (!hasSelection()) { showAll(); return; }
    m_fpp = std::max(0.02, double(selEnd() - selStart()) / std::max(1, width()));
    m_first = selStart();
    m_all = false;
    fit();
    update();
    emit viewChanged();
}

void WaveView::zoomBy(double factor, int around)
{
    if (around < 0) around = int(m_first + width() * m_fpp / 2);
    const double x = xOf(around);
    m_fpp *= factor;
    fit();
    m_first = around - x * m_fpp;
    m_all = false;
    fit();
    update();
    emit viewChanged();
}

void WaveView::scrollTo(double frame)
{
    m_first = frame;
    fit();
    update();
}

void WaveView::resizeEvent(QResizeEvent *)
{
    if (m_all) { showAll(); return; }
    fit();
    emit viewChanged();
}

void WaveView::select(int from, int to)
{
    m_selA = std::clamp(from, 0, m_sample.frames());
    m_selB = std::clamp(to, 0, m_sample.frames());
    update();
    emit selectionChanged();
}

int WaveView::frameAt(double x) const { return std::clamp(int(std::lround(m_first + x * m_fpp)), 0, m_sample.frames()); }

WaveView::Handle WaveView::handleAt(const QPoint &p) const
{
    if (m_drawing) return None;
    const auto near = [&](double frame) { return std::abs(xOf(frame) - p.x()) <= 5; };
    // Loop flags are at the top, sustain flags at the bottom.
    if (m_sample.loop.active() && p.y() < height() / 2) {
        if (near(m_sample.loop.end)) return LoopEnd;
        if (near(m_sample.loop.start)) return LoopStart;
    }
    if (m_sample.sustain.active() && p.y() >= height() / 2) {
        if (near(m_sample.sustain.end)) return SustainEnd;
        if (near(m_sample.sustain.start)) return SustainStart;
    }
    return None;
}

void WaveView::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    QPainter p(this);
    p.fillRect(rect(), t.window);
    if (m_sample.isEmpty()) return;
    const SampleData &d = *m_sample.data;
    const int n = d.frames(), top = kRuler, h = height() - kRuler;

    if (hasSelection()) p.fillRect(QRectF(xOf(selStart()), top, std::max(1.0, xOf(selEnd()) - xOf(selStart())), h), t.selection);
    const auto shade = [&](const Loop &l, QColor c, bool upper) {
        if (!l.active()) return;
        c.setAlpha(38);
        p.fillRect(QRectF(xOf(l.start), upper ? top : top + h / 2.0, xOf(l.end) - xOf(l.start), h / 2.0), c);
    };
    shade(m_sample.loop, t.good, true);
    shade(m_sample.sustain, t.effect, false);

    // The wave: for every pixel, a line from the lowest to the highest value.
    const int lanes = d.channels;
    for (int ch = 0; ch < lanes; ++ch) {
        const double mid = top + h * (ch + 0.5) / lanes, scale = h * 0.47 / lanes / 32768.0;
        p.setPen(t.line);
        p.drawLine(QPointF(0, mid), QPointF(width(), mid));
        p.setPen(t.accent);
        if (m_fpp > 1.5) {
            QVector<QLineF> lines;
            lines.reserve(width());
            for (int x = 0; x < width(); ++x) {
                const int a = int(m_first + x * m_fpp), b = std::min(n, int(m_first + (x + 1) * m_fpp) + 1);
                if (a >= n) break;
                int lo = 32767, hi = -32768;
                const int stride = std::max(1, (b - a) / 400);  // plenty when zoomed far out
                for (int i = a; i < b; i += stride) {
                    const int v = d.pcm[size_t(i) * size_t(lanes) + size_t(ch)];
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                }
                lines << QLineF(x + 0.5, mid - hi * scale, x + 0.5, mid - lo * scale + 1);
            }
            p.drawLines(lines);
        } else {
            QPolygonF line;
            p.setRenderHint(QPainter::Antialiasing);
            for (int i = std::max(0, int(m_first)); i < n; ++i) {
                const double x = xOf(i);
                line << QPointF(x, mid - d.pcm[size_t(i) * size_t(lanes) + size_t(ch)] * scale);
                if (x > width()) break;
            }
            p.drawPolyline(line);
            if (m_fpp < 0.15) {
                p.setBrush(t.accent);
                for (const QPointF &q : line) p.drawEllipse(q, 2, 2);
                p.setBrush(Qt::NoBrush);
            }
            p.setRenderHint(QPainter::Antialiasing, false);
        }
    }

    const auto flag = [&](int frame, const QColor &c, const QString &text, bool upper, bool isEnd) {
        const double x = xOf(frame);
        if (x < -60 || x > width() + 60) return;
        p.setPen(QPen(c, 2));
        p.drawLine(QPointF(x, upper ? top : top + h / 2), QPointF(x, upper ? top + h / 2 : height()));
        const int w = p.fontMetrics().horizontalAdvance(text) + 8;
        const QRectF r(isEnd ? x - w : x, upper ? top : height() - 17, w, 17);
        p.fillRect(r, c);
        p.setPen(t.window);
        p.drawText(r, Qt::AlignCenter, text);
    };
    if (m_sample.loop.active()) { flag(m_sample.loop.start, t.good, "loop start", true, false); flag(m_sample.loop.end, t.good, "loop end", true, true); }
    if (m_sample.sustain.active()) { flag(m_sample.sustain.start, t.effect, "hold start", false, false); flag(m_sample.sustain.end, t.effect, "hold end", false, true); }

    // Time ruler, assuming playback at the original pitch.
    p.fillRect(0, 0, width(), kRuler, t.panel);
    p.setPen(t.dim);
    const double secondsPerPixel = m_fpp / m_sample.c5speed;
    double stepSeconds = 0.001;
    for (int k = 0; stepSeconds / secondsPerPixel < 70; ++k) stepSeconds *= (k % 3 == 1) ? 2.5 : 2;
    for (double s = std::floor(m_first / m_sample.c5speed / stepSeconds) * stepSeconds; xOf(s * m_sample.c5speed) < width(); s += stepSeconds) {
        const double x = xOf(s * m_sample.c5speed);
        p.drawLine(QPointF(x, kRuler - 5), QPointF(x, kRuler));
        p.drawText(QPointF(x + 3, kRuler - 5), stepSeconds < 0.1 ? QString("%1 ms").arg(std::lround(s * 1000)) : QString("%1 s").arg(s, 0, 'g', 3));
    }
    if (m_play >= 0) {
        p.setPen(QPen(t.warn, 2));
        p.drawLine(QPointF(xOf(m_play), top), QPointF(xOf(m_play), height()));
    }
    if (hasFocus()) { p.setPen(t.accent); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
}

void WaveView::mousePressEvent(QMouseEvent *e)
{
    if (m_sample.isEmpty() || e->button() != Qt::LeftButton) return;
    if (m_drawing) {
        m_stroke = {QPoint(frameAt(e->pos().x()), 0)};
        mouseMoveEvent(e);
        return;
    }
    m_drag = handleAt(e->pos());
    if (m_drag != None) return;
    m_selecting = true;
    m_selB = frameAt(e->pos().x());
    if (!(e->modifiers() & Qt::ShiftModifier)) m_selA = m_selB;
    update();
    emit selectionChanged();
}

void WaveView::mouseMoveEvent(QMouseEvent *e)
{
    if (m_sample.isEmpty()) return;
    const int frame = frameAt(e->pos().x());
    if (m_drawing && (e->buttons() & Qt::LeftButton)) {
        const int lanes = m_sample.data->channels, h = height() - kRuler;
        const double lane = double(h) / lanes, y = std::fmod(std::clamp<double>(e->pos().y() - kRuler, 0, h - 1), lane);
        m_stroke.push_back({std::min(frame, m_sample.frames() - 1), int(std::clamp((0.5 - y / lane) / 0.47 * 32767, -32768.0, 32767.0))});
        if (m_stroke.size() == 2) m_stroke[0].setY(m_stroke[1].y());
        emit drawn(m_stroke);
        m_stroke = {m_stroke.back()};
        return;
    }
    if (m_drag != None) {
        const bool sustain = m_drag == SustainStart || m_drag == SustainEnd;
        Loop &l = sustain ? m_sample.sustain : m_sample.loop;
        if (m_drag == LoopStart || m_drag == SustainStart) l.start = std::clamp(frame, 0, l.end - 1);
        else l.end = std::clamp(frame, l.start + 1, m_sample.frames());
        update();
        emit loopDragged(sustain, l.start, l.end, false);
        return;
    }
    if (m_selecting) {
        m_selB = frame;
        update();
        emit selectionChanged();
        return;
    }
    if (!m_drawing) setCursor(handleAt(e->pos()) != None ? Qt::SizeHorCursor : Qt::IBeamCursor);
}

void WaveView::mouseReleaseEvent(QMouseEvent *)
{
    if (m_drag != None) {
        const bool sustain = m_drag == SustainStart || m_drag == SustainEnd;
        const Loop l = sustain ? m_sample.sustain : m_sample.loop;
        m_drag = None;
        emit loopDragged(sustain, l.start, l.end, true);
    }
    // A plain click only clears the selection; a tiny drag is a slip.
    if (m_selecting && std::abs(m_selA - m_selB) < 2 * m_fpp) { m_selA = m_selB; emit selectionChanged(); }
    m_selecting = false;
    m_stroke.clear();
    update();
}

void WaveView::mouseDoubleClickEvent(QMouseEvent *) { if (!m_drawing) select(0, m_sample.frames()); }

void WaveView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ShiftModifier || std::abs(e->angleDelta().x()) > std::abs(e->angleDelta().y())) {
        const int d = e->angleDelta().x() ? e->angleDelta().x() : e->angleDelta().y();
        scrollTo(m_first - d * m_fpp);
        emit viewChanged();
    } else if (e->angleDelta().y()) {
        zoomBy(e->angleDelta().y() > 0 ? 0.8 : 1.25, frameAt(e->position().x()));
    }
    e->accept();
}
