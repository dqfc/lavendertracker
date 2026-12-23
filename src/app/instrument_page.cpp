#include "instrument_page.h"

#include "controls.h"
#include "help.h"
#include "session.h"
#include "theme.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTabBar>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

// ========================================================== envelope view ===

EnvelopeView::EnvelopeView(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(130);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void EnvelopeView::setEnvelope(const Envelope &e, bool centred, double secondsPerTick, const QString &top, const QString &bottom)
{
    m_env = e;
    m_centred = centred;
    m_seconds = secondsPerTick;
    m_top = top;
    m_bottom = bottom;
    // Leave room on the right to drag the last point further out.
    if (!m_dragging) m_span = std::max(48, int(e.length() * 1.3));
    m_current = std::min(m_current, int(e.points.size()) - 1);
    update();
}

void EnvelopeView::setPlayTick(int tick)
{
    if (tick == m_play) return;
    m_play = tick;
    update();
}

QRectF EnvelopeView::area() const { return QRectF(rect()).adjusted(12, 10, -12, -24); }

QPointF EnvelopeView::toScreen(const EnvPoint &p) const
{
    const QRectF a = area();
    const double v = m_centred ? (p.value + 32) / 64.0 : p.value / 64.0;
    return {a.left() + a.width() * p.tick / m_span, a.bottom() - a.height() * v};
}

EnvPoint EnvelopeView::fromScreen(const QPointF &p) const
{
    const QRectF a = area();
    const int v = int(std::lround(std::clamp((a.bottom() - p.y()) / a.height(), 0.0, 1.0) * 64));
    return {int(std::lround(std::clamp((p.x() - a.left()) / a.width(), 0.0, 1.0) * m_span)), m_centred ? v - 32 : v};
}

int EnvelopeView::pointAt(const QPointF &p) const
{
    for (int i = int(m_env.points.size()) - 1; i >= 0; --i)
        if (QLineF(toScreen(m_env.points[size_t(i)]), p).length() < 10) return i;
    return -1;
}

void EnvelopeView::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), t.window);
    const QRectF a = area();
    const auto xOf = [&](double tick) { return a.left() + a.width() * tick / m_span; };

    p.setPen(QPen(t.line, 1));
    for (int i = 0; i <= 4; ++i) p.drawLine(QPointF(a.left(), a.top() + a.height() * i / 4), QPointF(a.right(), a.top() + a.height() * i / 4));
    if (m_centred) { p.setPen(QPen(t.dim, 1, Qt::DashLine)); p.drawLine(QPointF(a.left(), a.center().y()), QPointF(a.right(), a.center().y())); }
    p.setPen(t.dim);
    const double total = m_span * m_seconds;
    double step = 0.05;
    while (total / step > 12) step *= 2;
    for (double s = 0; s < total; s += step) {
        const double x = xOf(s / m_seconds);
        p.drawLine(QPointF(x, a.bottom()), QPointF(x, a.bottom() + 4));
        p.drawText(QPointF(x + 2, height() - 6), QString("%1 s").arg(s, 0, 'g', 3));
    }
    p.drawText(a.adjusted(4, 2, -4, 0), Qt::AlignTop | Qt::AlignRight, m_top);
    p.drawText(a.adjusted(4, 0, -4, -2), Qt::AlignBottom | Qt::AlignRight, m_bottom);
    if (m_env.points.empty()) {
        p.drawText(a, Qt::AlignCenter, "Double-click to add points, or choose a ready-made shape below.");
        return;
    }

    const auto at = [&](int i) { return m_env.points[size_t(std::clamp(i, 0, int(m_env.points.size()) - 1))].tick; };
    if (m_env.loop) {
        QColor c = t.good;
        c.setAlpha(40);
        p.fillRect(QRectF(QPointF(xOf(at(m_env.loopStart)), a.top()), QPointF(std::max(xOf(at(m_env.loopEnd)), xOf(at(m_env.loopStart)) + 2), a.bottom())), c);
        p.setPen(t.good);
        p.drawText(QPointF(xOf(at(m_env.loopStart)) + 4, a.top() + 14), "repeats");
    }
    if (m_env.sustain) {
        const double x = xOf(at(m_env.susEnd));
        p.setPen(QPen(t.effect, 2, Qt::DashLine));
        p.drawLine(QPointF(x, a.top()), QPointF(x, a.bottom()));
        p.drawText(QPointF(x + 5, a.bottom() - 6), "waits here while held");
    }
    QPolygonF line;
    for (const EnvPoint &e : m_env.points) line << toScreen(e);
    QPolygonF filled = line;
    filled << QPointF(line.last().x(), a.bottom()) << QPointF(line.first().x(), a.bottom());
    QColor c = m_env.enabled ? t.accent : t.dim;
    QColor soft = c;
    soft.setAlpha(36);
    p.setPen(Qt::NoPen);
    p.setBrush(soft);
    if (!m_centred) p.drawPolygon(filled);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c, 2));
    p.drawPolyline(line);
    for (int i = 0; i < line.size(); ++i) {
        p.setBrush(i == m_current ? t.text : c);
        p.drawEllipse(line[i], 5, 5);
    }
    if (m_play >= 0 && m_env.enabled) {
        p.setPen(QPen(t.warn, 2));
        p.drawLine(QPointF(xOf(m_play), a.top()), QPointF(xOf(m_play), a.bottom()));
    }
    if (hasFocus()) { p.setPen(t.accent); p.setBrush(Qt::NoBrush); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
}

void EnvelopeView::mousePressEvent(QMouseEvent *e)
{
    m_current = pointAt(e->pos());
    if (e->button() == Qt::RightButton) { removeCurrent(); return; }
    m_dragging = m_current >= 0;
    emit currentChanged();
    update();
}

void EnvelopeView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging) { setCursor(pointAt(e->pos()) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor); return; }
    EnvPoint p = fromScreen(e->pos());
    // A point stays between its neighbours, and the first one at the start.
    const int i = m_current, n = int(m_env.points.size());
    if (i == 0) p.tick = 0;
    else p.tick = std::max(p.tick, m_env.points[size_t(i - 1)].tick + 1);
    if (i + 1 < n) p.tick = std::min(p.tick, m_env.points[size_t(i + 1)].tick - 1);
    m_env.points[size_t(i)] = p;
    update();
    emit changed(m_env);
}

void EnvelopeView::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
    m_span = std::max(48, int(m_env.length() * 1.3));
    update();
}

void EnvelopeView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || pointAt(e->pos()) >= 0 || int(m_env.points.size()) >= kMaxEnvPoints) return;
    EnvPoint p = fromScreen(e->pos());
    if (m_env.points.empty()) p.tick = 0;
    int i = 0;
    while (i < int(m_env.points.size()) && m_env.points[size_t(i)].tick < p.tick) ++i;
    if (i < int(m_env.points.size()) && m_env.points[size_t(i)].tick == p.tick) return;
    m_env.points.insert(m_env.points.begin() + i, p);
    for (int *mark : {&m_env.loopStart, &m_env.loopEnd, &m_env.susStart, &m_env.susEnd})
        if (*mark >= i && m_env.points.size() > 1) ++*mark;
    m_env.enabled = true;
    m_current = i;
    emit changed(m_env);
    emit currentChanged();
}

void EnvelopeView::removeCurrent()
{
    if (m_current < 0 || m_env.points.size() <= 1) return;
    m_env.points.erase(m_env.points.begin() + m_current);
    for (int *mark : {&m_env.loopStart, &m_env.loopEnd, &m_env.susStart, &m_env.susEnd})
        if (*mark > m_current) --*mark;
    m_env.sanitize(m_centred ? -32 : 0, m_centred ? 32 : 64);
    m_current = -1;
    emit changed(m_env);
    emit currentChanged();
}

void EnvelopeView::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) { removeCurrent(); return; }
    const int n = int(m_env.points.size());
    if (n && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right)) {
        m_current = std::clamp(m_current + (e->key() == Qt::Key_Left ? -1 : 1), 0, n - 1);
        update();
        emit currentChanged();
        return;
    }
    if (m_current >= 0 && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
        int &v = m_env.points[size_t(m_current)].value;
        v = std::clamp(v + (e->key() == Qt::Key_Up ? 1 : -1), m_centred ? -32 : 0, m_centred ? 32 : 64);
        emit changed(m_env);
        return;
    }
    QWidget::keyPressEvent(e);
}

// ================================================================ presets ===

struct EnvelopePreset { const char *name; std::vector<EnvPoint> points; int sustain, loopStart, loopEnd; int fade; };

static const std::vector<EnvelopePreset> &presetsFor(int which, bool filter)
{
    static const std::vector<EnvelopePreset> volume = {
        {"Pluck (like a guitar)", {{0, 64}, {6, 40}, {20, 16}, {48, 0}}, -1, -1, -1, -1},
        {"Piano (fades while held)", {{0, 64}, {8, 48}, {60, 24}, {180, 0}}, -1, -1, -1, 80},
        {"Organ (steady while held)", {{0, 64}, {10, 64}}, 1, -1, -1, 200},
        {"Swell (slow start)", {{0, 0}, {40, 64}, {60, 56}}, 2, -1, -1, 32},
        {"Short blip", {{0, 64}, {3, 48}, {8, 0}}, -1, -1, -1, -1},
        {"Pulsing", {{0, 64}, {6, 12}, {12, 64}}, -1, 0, 2, 64}};
    static const std::vector<EnvelopePreset> pan = {
        {"Left to right", {{0, -32}, {60, 32}}, -1, -1, -1, -1},
        {"Swing side to side", {{0, 0}, {20, 28}, {60, -28}, {80, 0}}, -1, 0, 3, -1},
        {"Start wide, settle in the middle", {{0, -28}, {30, 0}}, -1, -1, -1, -1}};
    static const std::vector<EnvelopePreset> pitch = {
        {"Drop at the start (drums, zaps)", {{0, 32}, {3, 8}, {8, 0}}, -1, -1, -1, -1},
        {"Scoop up into the note", {{0, -6}, {6, 0}}, -1, -1, -1, -1},
        {"Vibrato", {{0, 0}, {30, 0}, {33, 1}, {39, -1}, {42, 0}}, -1, 1, 4, -1},
        {"Octave jump", {{0, 0}, {5, 0}, {6, 24}, {12, 24}}, -1, -1, -1, -1}};
    static const std::vector<EnvelopePreset> filterShapes = {
        {"Bright start, then dark (synth bass)", {{0, 32}, {8, 4}, {30, -12}}, 2, -1, -1, -1},
        {"Slowly opening", {{0, -20}, {90, 32}}, -1, -1, -1, -1},
        {"Wah-wah", {{0, -10}, {12, 26}, {24, -10}}, -1, 0, 2, -1}};
    return which == 0 ? volume : which == 1 ? pan : filter ? filterShapes : pitch;
}

// =================================================================== page ===

InstrumentPage::InstrumentPage(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    QVBoxLayout *outer = scrollingPage(this);
    outer->setContentsMargins(10, 8, 10, 8);
    m_empty = new QLabel("Choose or add an instrument in the list on the left to change how it behaves.", this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    outer->addWidget(m_empty);
    m_body = new QWidget(this);
    outer->addWidget(m_body, 1);
    auto *box = new QVBoxLayout(m_body);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(6);

    // --- envelopes ---
    auto *top = new QHBoxLayout;
    m_which = new QTabBar(m_body);
    m_which->addTab("Volume shape");
    m_which->addTab("Left/right shape");
    m_which->addTab("Pitch or filter shape");
    m_which->setExpanding(false);
    m_which->setDrawBase(false);
    top->addWidget(m_which);
    top->addStretch(1);
    m_on = new QCheckBox("Use this shape", m_body);
    top->addWidget(m_on);
    box->addLayout(top);
    m_about = new QLabel(m_body);
    m_about->setWordWrap(true);
    m_about->setProperty("dim", true);
    box->addWidget(m_about);
    m_view = new EnvelopeView(m_body);
    box->addWidget(m_view, 1);

    auto *opts = new QHBoxLayout;
    opts->setSpacing(8);
    m_presets = new QComboBox(m_body);
    m_sustain = new QCheckBox("Wait at point", m_body);
    m_susPoint = new QSpinBox(m_body);
    m_loop = new QCheckBox("Repeat points", m_body);
    m_loopStart = new QSpinBox(m_body);
    m_loopEnd = new QSpinBox(m_body);
    m_carry = new QCheckBox("Carry on", m_body);
    m_isFilter = new QCheckBox("Controls the filter", m_body);
    for (QSpinBox *s : {m_susPoint, m_loopStart, m_loopEnd}) { s->setRange(1, kMaxEnvPoints); s->setKeyboardTracking(false); }
    opts->addWidget(m_presets);
    opts->addWidget(m_isFilter);
    opts->addStretch(1);
    opts->addWidget(m_sustain);
    opts->addWidget(m_susPoint);
    opts->addWidget(m_loop);
    opts->addWidget(m_loopStart);
    opts->addWidget(new QLabel("to", m_body));
    opts->addWidget(m_loopEnd);
    opts->addWidget(m_carry);
    box->addLayout(opts);

    Help::describe(m_which, "Shapes (envelopes)", "An envelope is a line that changes something while a note plays: its loudness, its place between the speakers, or its pitch or brightness.", {}, "instrument-page");
    Help::describe(m_on, "Use this shape", "Switches the envelope on or off without losing the drawing.", {}, "instrument-page");
    Help::describe(m_view, "Envelope", "Time runs from left to right, starting when the note is played. Drag the dots, double-click to add one, right-click a dot to remove it. Hold a piano key to hear it.", {}, "instrument-page");
    Help::describe(m_presets, "Ready-made shapes", "A quick way to start. Pick one, listen, then drag the dots to taste.", {}, "instrument-page");
    Help::describe(m_sustain, "Wait while the note is held", "The envelope stops at this point until the note is released, then carries on. This is what makes an organ keep sounding and then stop.", {}, "instrument-page");
    Help::describe(m_susPoint, "Waiting point", "Which dot to wait at, counted from 1 on the left.", {}, "instrument-page");
    Help::describe(m_loop, "Repeat part of the shape", "Goes round between two dots for as long as the note plays, for pulsing or wobbling sounds.", {}, "instrument-page");
    Help::describe(m_loopStart, "Repeat from", "The dot at which the repeated part begins, counted from 1.", {}, "instrument-page");
    Help::describe(m_loopEnd, "Repeat to", "The dot at which it jumps back.", {}, "instrument-page");
    Help::describe(m_carry, "Carry on between notes", "The next note continues the shape where the last one left off, instead of starting over.", {}, "instrument-page");
    Help::describe(m_isFilter, "Control the filter instead of the pitch", "When ticked, this shape changes the brightness of the sound. The filter must also be on, in the box below.", {}, "instrument-page");

    // --- the rest ---
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    const auto group = [&](const QString &title) {
        auto *g = new QGroupBox(title, m_body);
        auto *f = new QFormLayout(g);
        f->setVerticalSpacing(5);
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        row->addWidget(g, 1);
        return f;
    };
    QFormLayout *notes = group("When notes meet");
    m_nna = new QComboBox(m_body);
    m_nna->addItems({"stops at once", "rings on", "is released (note off)", "fades out"});
    m_dupCheck = new QComboBox(m_body);
    m_dupCheck->addItems({"let them pile up", "same note", "same sample", "same instrument"});
    m_dupAction = new QComboBox(m_body);
    m_dupAction->addItems({"stop it", "release it", "fade it out"});
    m_fade = new ValueSlider(0, 256, m_body);
    m_fadeText = new QLabel(m_body);
    m_fadeText->setProperty("dim", true);
    m_fadeText->setWordWrap(true);
    notes->addRow("The old note", m_nna);
    notes->addRow("Already ringing", m_dupCheck);
    notes->addRow("... then", m_dupAction);
    notes->addRow("Fade speed", m_fade);
    notes->addRow(m_fadeText);
    Help::describe(m_nna, "When a new note starts", "What happens to the note that is still playing in the same channel. \"Rings on\" suits bells and pianos, \"stops at once\" suits basses and leads. Trackers call this the New Note Action.", {}, "instrument-page");
    Help::describe(m_dupCheck, "If it is already ringing", "Keeps notes from piling up endlessly when old notes ring on. For example, playing the same bell twice can stop the first one.", {}, "instrument-page");
    Help::describe(m_dupAction, "What to do about it", "How to end the old note when the check above finds one.", {}, "instrument-page");
    Help::describe(m_fade, "Fade speed", "How quickly a note dies away once it is released. 0 means never: such a note can ring for ever. Small numbers give long, gentle endings.", {}, "instrument-page");

    QFormLayout *filter = group("Filter (brightness)");
    m_filterOn = new QCheckBox("Filter on", m_body);
    m_cutoff = new ValueSlider(0, 127, m_body);
    m_resonance = new ValueSlider(0, 127, m_body);
    filter->addRow(m_filterOn);
    filter->addRow("Brightness", m_cutoff);
    filter->addRow("Resonance", m_resonance);
    m_keyMap = new QPushButton("Key map...", m_body);
    m_keyMapText = new QLabel(m_body);
    m_keyMapText->setProperty("dim", true);
    m_keyMapText->setWordWrap(true);
    filter->addRow(m_keyMap);
    filter->addRow(m_keyMapText);
    Help::describe(m_filterOn, "Filter", "Softens the sound by taking away high tones. The classic synthesizer effect.", {}, "instrument-page");
    Help::describe(m_cutoff, "Brightness (cutoff)", "How much of the high end is left. Low is dark and muffled, 127 lets everything through.", {}, "instrument-page");
    Help::describe(m_resonance, "Resonance", "Adds a ringing emphasis right where the filter starts to cut. A little gives character, a lot gives the squelchy \"acid\" sound.", {}, "instrument-page");
    Help::describe(m_keyMap, "Key map", "Decides which sample each piano key plays. This is how one instrument can hold a whole drum kit.", {}, "instrument-page");

    QFormLayout *level = group("Level and variation");
    m_volume = new ValueSlider(0, 128, m_body);
    m_usePan = new QCheckBox("Position", m_body);
    m_pan = new ValueSlider(0, 64, m_body);
    m_randVol = new ValueSlider(0, 100, m_body, "%");
    m_randPan = new ValueSlider(0, 64, m_body);
    level->addRow("Volume", m_volume);
    level->addRow(m_usePan, m_pan);
    level->addRow("Vary volume", m_randVol);
    level->addRow("Vary position", m_randPan);
    Help::describe(m_volume, "Instrument volume", "Makes the whole instrument louder or quieter, everywhere in the song. The best place to balance instruments against each other.", {}, "instrument-page");
    Help::describe(m_usePan, "Use its own position", "Tick this to always place the instrument at a certain spot between left and right. Otherwise the channel decides.", {}, "instrument-page");
    Help::describe(m_pan, "Position", "0 is left, 32 the middle, 64 right.", {}, "instrument-page");
    Help::describe(m_randVol, "Vary the volume", "Makes each note randomly a little louder or quieter, as a human player would. 5 to 15% makes hi-hats sound much less mechanical.", {}, "instrument-page");
    Help::describe(m_randPan, "Vary the position", "Places each note randomly a little to the left or right.", {}, "instrument-page");
    box->addLayout(row);

    // --- wiring ---
    connect(m_which, &QTabBar::currentChanged, this, &InstrumentPage::refresh);
    connect(m_view, &EnvelopeView::changed, this, [this](const Envelope &e) { editEnvelope("Change envelope", [&](Envelope &x) { x = e; }, "points"); });
    connect(m_on, &QCheckBox::toggled, this, [this](bool on) {
        editEnvelope(on ? "Envelope on" : "Envelope off", [&](Envelope &e) {
            e.enabled = on;
            if (on && e.points.empty()) e.points = m_which->currentIndex() == 0 ? std::vector<EnvPoint>{{0, 64}, {24, 48}, {48, 0}} : std::vector<EnvPoint>{{0, 0}, {48, 0}};
        });
    });
    connect(m_presets, QOverload<int>::of(&QComboBox::activated), this, &InstrumentPage::applyPreset);
    connect(m_sustain, &QCheckBox::toggled, this, [this](bool on) {
        editEnvelope("Envelope hold", [&](Envelope &e) {
            e.sustain = on;
            if (on && m_view->current() >= 0) e.susStart = e.susEnd = m_view->current();
        });
    });
    connect(m_susPoint, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) { editEnvelope("Envelope hold", [v](Envelope &e) { e.susStart = e.susEnd = v - 1; }); });
    connect(m_loop, &QCheckBox::toggled, this, [this](bool on) {
        editEnvelope("Envelope repeat", [&](Envelope &e) {
            e.loop = on;
            if (on && e.loopStart == e.loopEnd) { e.loopStart = 0; e.loopEnd = int(e.points.size()) - 1; }
        });
    });
    connect(m_loopStart, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) { editEnvelope("Envelope repeat", [v](Envelope &e) { e.loopStart = v - 1; e.loopEnd = std::max(e.loopEnd, v - 1); }); });
    connect(m_loopEnd, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) { editEnvelope("Envelope repeat", [v](Envelope &e) { e.loopEnd = v - 1; e.loopStart = std::min(e.loopStart, v - 1); }); });
    connect(m_carry, &QCheckBox::toggled, this, [this](bool on) { editEnvelope("Envelope carry", [on](Envelope &e) { e.carry = on; }); });
    connect(m_isFilter, &QCheckBox::toggled, this, [this](bool on) {
        edit("Pitch or filter", [on](Instrument &i) { i.pitchEnvIsFilter = on; if (on && i.cutoff < 0) i.cutoff = 100; });
    });
    connect(m_nna, QOverload<int>::of(&QComboBox::activated), this, [this](int v) { edit("New note action", [v](Instrument &i) { i.nna = NewNoteAction(v); }); });
    connect(m_dupCheck, QOverload<int>::of(&QComboBox::activated), this, [this](int v) { edit("Duplicate check", [v](Instrument &i) { i.dupCheck = DupCheck(v); }); });
    connect(m_dupAction, QOverload<int>::of(&QComboBox::activated), this, [this](int v) { edit("Duplicate action", [v](Instrument &i) { i.dupAction = DupAction(v); }); });
    connect(m_fade, &ValueSlider::edited, this, [this](int v) { edit("Fade speed", [v](Instrument &i) { i.fadeOut = v; }, "fade"); });
    connect(m_filterOn, &QCheckBox::toggled, this, [this](bool on) { edit(on ? "Filter on" : "Filter off", [on](Instrument &i) { i.cutoff = on ? 90 : -1; i.resonance = on ? 20 : -1; }); });
    connect(m_cutoff, &ValueSlider::edited, this, [this](int v) { edit("Filter brightness", [v](Instrument &i) { i.cutoff = v; }, "cutoff"); });
    connect(m_resonance, &ValueSlider::edited, this, [this](int v) { edit("Filter resonance", [v](Instrument &i) { i.resonance = v; }, "resonance"); });
    connect(m_volume, &ValueSlider::edited, this, [this](int v) { edit("Instrument volume", [v](Instrument &i) { i.globalVolume = v; }, "volume"); });
    connect(m_usePan, &QCheckBox::toggled, this, [this](bool on) { edit("Instrument position", [&](Instrument &i) { i.panning = on ? m_pan->value() : -1; }); });
    connect(m_pan, &ValueSlider::edited, this, [this](int v) { edit("Instrument position", [v](Instrument &i) { i.panning = v; }, "pan"); });
    connect(m_randVol, &ValueSlider::edited, this, [this](int v) { edit("Vary volume", [v](Instrument &i) { i.randomVolume = v; }, "rv"); });
    connect(m_randPan, &ValueSlider::edited, this, [this](int v) { edit("Vary position", [v](Instrument &i) { i.randomPanning = v; }, "rp"); });
    connect(m_keyMap, &QPushButton::clicked, this, &InstrumentPage::openKeyMap);

    connect(session, &Session::songChanged, this, [this](unsigned c) { if (c & (ChangedInstruments | ChangedSettings)) refresh(); });
    connect(session, &Session::instrumentChanged, this, &InstrumentPage::refresh);
    new PianoKeyFilter(session, this);
    refresh();
}

const Envelope &InstrumentPage::envelopeOf(const Instrument &ins) const
{
    return m_which->currentIndex() == 0 ? ins.volEnv : m_which->currentIndex() == 1 ? ins.panEnv : ins.pitchEnv;
}

void InstrumentPage::edit(const QString &what, const std::function<void(Instrument &)> &f, const QString &mergeKey)
{
    const int number = m_session->instrument();
    if (!m_session->song().instrument(number)) return;
    m_session->edit(what, ChangedInstruments, [&](Song &s) { f(s.editInstrument(number)); },
                    mergeKey.isEmpty() ? QString() : QString("ins.%1.%2").arg(number).arg(mergeKey));
}

void InstrumentPage::editEnvelope(const QString &what, const std::function<void(Envelope &)> &f, const QString &mergeKey)
{
    const int which = m_which->currentIndex();
    edit(what, [&](Instrument &i) {
        Envelope &e = which == 0 ? i.volEnv : which == 1 ? i.panEnv : i.pitchEnv;
        f(e);
        e.sanitize(which == 0 ? 0 : -32, which == 0 ? 64 : 32);
    }, mergeKey.isEmpty() ? QString() : mergeKey + QString::number(which));
}

void InstrumentPage::applyPreset(int index)
{
    const Instrument *ins = m_session->song().instrument(m_session->instrument());
    if (!ins || index < 1) return;
    const int which = m_which->currentIndex();
    const EnvelopePreset &p = presetsFor(which, ins->pitchEnvIsFilter)[size_t(index - 1)];
    edit(QString("Shape: %1").arg(p.name), [&](Instrument &i) {
        Envelope e;
        e.enabled = true;
        e.points = p.points;
        if (p.sustain >= 0) { e.sustain = true; e.susStart = e.susEnd = p.sustain; }
        if (p.loopStart >= 0) { e.loop = true; e.loopStart = p.loopStart; e.loopEnd = p.loopEnd; }
        (which == 0 ? i.volEnv : which == 1 ? i.panEnv : i.pitchEnv) = e;
        if (p.fade >= 0) i.fadeOut = p.fade;
        if (which == 2 && i.pitchEnvIsFilter && i.cutoff < 0) i.cutoff = 100;
    });
    m_session->noteOn(0x40001, kNoteMiddleC);
    m_session->noteOff(0x40001);
}

void InstrumentPage::refresh()
{
    const Instrument *ins = m_session->song().instrument(m_session->instrument());
    m_empty->setVisible(!ins);
    m_body->setVisible(ins);
    if (!ins) return;
    const int which = m_which->currentIndex();
    const Envelope &e = envelopeOf(*ins);
    const bool filter = which == 2 && ins->pitchEnvIsFilter;
    static const char *const about[4] = {
        "How loud a note is from the moment it starts. Falling to the bottom ends the note.",
        "Moves a note between the left and right speaker while it plays.",
        "Bends the pitch while a note plays. The dashed middle line is the normal pitch; the top is 16 semitones higher.",
        "Changes the brightness while a note plays. The top is the filter's full setting, the bottom is closed."};
    m_about->setText(about[filter ? 3 : which]);
    const double secondsPerTick = 2.5 / m_session->song().tempo;
    static const char *const tops[4] = {"loud", "right", "higher", "bright"}, *const bottoms[4] = {"silent", "left", "lower", "dark"};
    m_view->setEnvelope(e, which != 0, secondsPerTick, tops[filter ? 3 : which], bottoms[filter ? 3 : which]);

    const auto check = [](QCheckBox *b, bool on) { const QSignalBlocker x(b); b->setChecked(on); };
    check(m_on, e.enabled);
    check(m_sustain, e.sustain);
    check(m_loop, e.loop);
    check(m_carry, e.carry);
    check(m_isFilter, ins->pitchEnvIsFilter);
    m_isFilter->setVisible(which == 2);
    const int n = std::max(1, int(e.points.size()));
    for (QSpinBox *s : {m_susPoint, m_loopStart, m_loopEnd}) { const QSignalBlocker x(s); s->setMaximum(n); }
    showValue(m_susPoint, e.susEnd + 1);
    showValue(m_loopStart, e.loopStart + 1);
    showValue(m_loopEnd, e.loopEnd + 1);
    const bool on = e.enabled;
    for (QWidget *w : std::initializer_list<QWidget *>{m_sustain, m_loop, m_carry}) w->setEnabled(on);
    m_susPoint->setEnabled(on && e.sustain);
    m_loopStart->setEnabled(on && e.loop);
    m_loopEnd->setEnabled(on && e.loop);
    {
        const QSignalBlocker x(m_presets);
        m_presets->clear();
        m_presets->addItem("Ready-made shapes...");
        for (const EnvelopePreset &p : presetsFor(which, ins->pitchEnvIsFilter)) m_presets->addItem(p.name);
    }

    showValue(m_nna, int(ins->nna));
    showValue(m_dupCheck, int(ins->dupCheck));
    showValue(m_dupAction, int(ins->dupAction));
    m_dupAction->setEnabled(ins->dupCheck != DupCheck::Off);
    m_fade->setValue(ins->fadeOut);
    m_fadeText->setText(ins->fadeOut == 0 ? "Released notes never fade." : QString("Released notes fade in about %1 s.").arg(1024.0 / ins->fadeOut * secondsPerTick, 0, 'g', 2));
    check(m_filterOn, ins->cutoff >= 0);
    m_cutoff->setValue(ins->cutoff >= 0 ? ins->cutoff : 127);
    m_resonance->setValue(std::max(0, ins->resonance));
    m_cutoff->setEnabled(ins->cutoff >= 0);
    m_resonance->setEnabled(ins->cutoff >= 0);
    m_volume->setValue(ins->globalVolume);
    check(m_usePan, ins->panning >= 0);
    m_pan->setEnabled(ins->panning >= 0);
    m_pan->setValue(ins->panning >= 0 ? ins->panning : 32);
    m_randVol->setValue(ins->randomVolume);
    m_randPan->setValue(ins->randomPanning);
    m_keyMapText->setText(ins->samples.size() > 1 ? QString("%1 samples, spread over the keys.").arg(ins->samples.size()) : QString("Every key plays the same sample."));
}

void InstrumentPage::tick()
{
    m_view->setPlayTick(m_session->audio().with([&](Player &p) { return p.envelopePosition(m_session->instrument(), m_which->currentIndex()); }));
}

// ================================================================ key map ===

void InstrumentPage::openKeyMap()
{
    const int number = m_session->instrument();
    const Instrument *ins = m_session->song().instrument(number);
    if (!ins) return;
    if (ins->samples.empty()) { emit message("Load a sample first. The key map decides which key plays which sample."); return; }
    auto map = ins->keymap;

    QDialog d(this);
    d.setWindowTitle("Key map");
    d.resize(470, 560);
    auto *box = new QVBoxLayout(&d);
    auto *intro = new QLabel("Choose which sample each piano key plays. Add samples with the + button on the Sound page.", &d);
    intro->setWordWrap(true);
    box->addWidget(intro);

    auto *form = new QHBoxLayout;
    auto *from = new QComboBox(&d), *to = new QComboBox(&d), *sample = new QComboBox(&d);
    for (int i = 1; i <= kNumNotes; ++i) { from->addItem(noteName(i)); to->addItem(noteName(i)); }
    for (size_t i = 0; i < ins->samples.size(); ++i) sample->addItem(QString("%1  %2").arg(i + 1).arg(ins->samples[i].name));
    from->setCurrentIndex(60);
    to->setCurrentIndex(60);
    auto *natural = new QCheckBox("Always at its original pitch (for drums)", &d);
    auto *apply = new QPushButton("Set these keys", &d);
    form->addWidget(new QLabel("Keys", &d));
    form->addWidget(from);
    form->addWidget(new QLabel("to", &d));
    form->addWidget(to);
    form->addWidget(new QLabel("play", &d));
    form->addWidget(sample, 1);
    box->addLayout(form);
    auto *form2 = new QHBoxLayout;
    form2->addWidget(natural, 1);
    form2->addWidget(apply);
    box->addLayout(form2);

    auto *table = new QTableWidget(kNumNotes, 3, &d);
    table->setHorizontalHeaderLabels({"Key", "Plays", "At pitch"});
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    const auto fill = [&] {
        for (int i = 0; i < kNumNotes; ++i) {
            const KeyMapEntry &k = map[size_t(i)];
            const bool ok = k.sample < ins->samples.size();
            table->setItem(i, 0, new QTableWidgetItem(noteName(i + 1)));
            table->setItem(i, 1, new QTableWidgetItem(ok ? QString("%1  %2").arg(k.sample + 1).arg(ins->samples[k.sample].name) : QString("(nothing)")));
            table->setItem(i, 2, new QTableWidgetItem(k.note == i + 1 ? QString("same as key") : noteName(k.note)));
        }
    };
    fill();
    table->selectRow(60);
    table->scrollToItem(table->item(60, 0), QAbstractItemView::PositionAtCenter);
    box->addWidget(table, 1);
    Help::describe(from, "First key", "The lowest key to change.");
    Help::describe(to, "Last key", "The highest key to change. Use the same key twice to change just one.");
    Help::describe(sample, "Sample", "The recording these keys will play.");
    Help::describe(natural, "Original pitch", "Ticked: every key plays the sample unchanged, as you want for drums. Unticked: higher keys play it higher, as for a melody instrument.");
    Help::describe(table, "All keys", "The complete map. Click a row to choose that key above, and select several rows to change them together.");
    connect(table, &QTableWidget::itemSelectionChanged, &d, [=] {
        int lo = kNumNotes, hi = -1;
        for (const QModelIndex &i : table->selectionModel()->selectedRows()) { lo = std::min(lo, i.row()); hi = std::max(hi, i.row()); }
        if (hi >= 0) { from->setCurrentIndex(lo); to->setCurrentIndex(hi); }
    });
    connect(apply, &QPushButton::clicked, &d, [&] {
        const int a = std::min(from->currentIndex(), to->currentIndex()), b = std::max(from->currentIndex(), to->currentIndex());
        for (int i = a; i <= b; ++i) map[size_t(i)] = {uint8_t(natural->isChecked() ? kNoteMiddleC : i + 1), uint8_t(sample->currentIndex())};
        const QSignalBlocker x(table);
        fill();
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
    connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    box->addWidget(buttons);
    if (d.exec() == QDialog::Accepted) edit("Key map", [&](Instrument &i) { i.keymap = map; });
}
