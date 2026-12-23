#include "piano_widget.h"

#include "help.h"
#include "piano_keys.h"
#include "session.h"
#include "theme.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

static const int kWhite[7] = {0, 2, 4, 5, 7, 9, 11};
static bool isBlack(int offset) { const int n = offset % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }

PianoKeyboard::PianoKeyboard(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    connect(session, &Session::notePlayed, this, [this](int note, bool on) {
        if (on) m_down.insert(note); else m_down.remove(note);
        update();
    });
    connect(session, &Session::settingsChanged, this, QOverload<>::of(&QWidget::update));
    connect(session, &Session::transportChanged, this, [this] { m_down.clear(); update(); });
}

// The typing keys cover two octaves and a third; show at least that much.
int PianoKeyboard::whiteKeys() const { return std::max(17, std::min(28, width() / 34)); }

QRectF PianoKeyboard::keyRect(int offset) const
{
    const double w = double(width()) / whiteKeys();
    const int octave = offset / 12, n = offset % 12;
    int white = 0;
    while (white < 6 && kWhite[white + 1] <= n) ++white;
    const double x = (octave * 7 + white) * w;
    if (!isBlack(offset)) return {x, 0, w, double(height())};
    return {x + w * 0.68, 0, w * 0.64, height() * 0.6};
}

int PianoKeyboard::offsetAt(const QPointF &p) const
{
    const int last = whiteKeys() / 7 * 12 + 12;
    for (int pass = 0; pass < 2; ++pass)       // black keys lie on top
        for (int i = 0; i < last; ++i)
            if (isBlack(i) == (pass == 0) && keyRect(i).contains(p)) return i;
    return -1;
}

void PianoKeyboard::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int first = m_session->octave() * 12 + 1;
    const int last = (whiteKeys() / 7 + 1) * 12;
    QFont small = font();
    small.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.5));
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < last; ++i) {
            const bool black = isBlack(i);
            if (black != (pass == 1)) continue;
            const QRectF r = keyRect(i).adjusted(0.5, -4, -0.5, -1);
            if (r.left() >= width()) continue;
            const int note = first + i;
            const bool down = m_down.contains(note);
            const int degree = (i - m_root + 12) % 12;
            const bool outside = m_scale && !(m_scale >> degree & 1);
            QColor fill = down ? t.accent : black ? QColor("#2c2540") : QColor("#f6f2ff");
            if (!down && outside) fill = black ? QColor("#4a4458") : QColor("#a9a3b8");
            if (note > kNoteMax) fill = t.panel;
            p.setPen(QColor("#5b5078"));
            p.setBrush(fill);
            p.drawRoundedRect(r, 3, 3);
            p.setFont(small);
            const QColor ink = down ? t.accentText : black ? QColor("#d9cffa") : QColor("#5b4a94");
            p.setPen(ink);
            const QStringList labels = PianoKeys::labels(i);
            // Two rows of typing keys overlap here, so a key can have two names.
            p.drawText(r.adjusted(0, 0, 0, black ? -4 : -18), Qt::AlignHCenter | Qt::AlignBottom, labels.join(black ? "\n" : " "));
            if (!black && i % 12 == 0) {
                QFont b = small;
                b.setBold(true);
                p.setFont(b);
                p.setPen(down ? t.accentText : QColor("#8a7fa8"));
                p.drawText(r.adjusted(0, 0, 0, -3), Qt::AlignHCenter | Qt::AlignBottom, noteName(note));
            }
            if (m_scale && degree == 0 && !down) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor("#7350cf"));
                p.drawEllipse(QPointF(r.center().x(), 8), 3, 3);
            }
        }
}

void PianoKeyboard::play(int offset)
{
    const int note = offset < 0 ? 0 : m_session->octave() * 12 + 1 + offset;
    if (note == m_mouseNote) return;
    m_session->noteOff(0x30000);
    m_mouseNote = note;
    if (note) m_session->noteOn(0x30000, note);
}

void PianoKeyboard::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton) play(offsetAt(e->pos())); }
void PianoKeyboard::mouseMoveEvent(QMouseEvent *e) { if (e->buttons() & Qt::LeftButton) play(offsetAt(e->pos())); }
void PianoKeyboard::mouseReleaseEvent(QMouseEvent *) { play(-1); }

bool PianoKeyboard::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const int i = offsetAt(he->pos());
        if (i < 0) return true;
        const QStringList keys = PianoKeys::labels(i);
        QToolTip::showText(he->globalPos(), Help::tooltipHtml("Note " + noteName(m_session->octave() * 12 + 1 + i),
            keys.isEmpty() ? QString("Click to play. No typing key reaches this one in this octave.") : QString("Click, or press %1 on your keyboard, to play it.").arg(keys.join(" or ")), {}), this, keyRect(i).toRect());
        return true;
    }
    return QWidget::event(e);
}

// ================================================================== panel ===

struct ScaleInfo { const char *name; unsigned mask; };
static unsigned maskOf(std::initializer_list<int> notes) { unsigned m = 0; for (int n : notes) m |= 1u << n; return m; }

static const std::vector<ScaleInfo> &scales()
{
    static const std::vector<ScaleInfo> list = {
        {"No scale", 0},
        {"Major (happy)", maskOf({0, 2, 4, 5, 7, 9, 11})},
        {"Minor (sad)", maskOf({0, 2, 3, 5, 7, 8, 10})},
        {"Major pentatonic (cannot go wrong)", maskOf({0, 2, 4, 7, 9})},
        {"Minor pentatonic (cannot go wrong)", maskOf({0, 3, 5, 7, 10})},
        {"Blues", maskOf({0, 3, 5, 6, 7, 10})},
        {"Dorian (cool, jazzy)", maskOf({0, 2, 3, 5, 7, 9, 10})},
        {"Harmonic minor (dramatic)", maskOf({0, 2, 3, 5, 7, 8, 11})},
    };
    return list;
}

PianoPanel::PianoPanel(Session *session, QWidget *parent) : QWidget(parent)
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(8, 6, 8, 8);
    row->setSpacing(10);
    m_keys = new PianoKeyboard(session, this);
    m_root = new QComboBox(this);
    m_root->addItems({"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
    m_scale = new QComboBox(this);
    for (const ScaleInfo &s : scales()) m_scale->addItem(s.name);
    m_scale->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_scale->setMinimumContentsLength(14);
    m_root->setFocusPolicy(Qt::NoFocus);
    m_scale->setFocusPolicy(Qt::NoFocus);
    auto *box = new QVBoxLayout;
    box->setSpacing(4);
    auto *label = new QLabel("Show a scale", this);
    label->setProperty("dim", true);
    box->addWidget(label);
    auto *pick = new QHBoxLayout;
    pick->addWidget(m_root);
    pick->addWidget(m_scale, 1);
    box->addLayout(pick);
    box->addStretch();
    row->addLayout(box);
    row->addWidget(m_keys, 1);

    Help::describe(m_keys, "Piano", "Your computer keyboard works as a piano. The letters show which key plays which note. You can also click here with the mouse. "
                   "It plays the instrument selected on the left.", {}, "patterns");
    Help::describe(m_root, "Key of the scale", "The note the scale starts on. It is marked with a dot on the piano. Songs usually feel \"at home\" on this note.", {}, "music");
    Help::describe(m_scale, "Scale helper", "Greys out the notes that do not belong to the chosen scale. Stay on the bright keys and almost everything sounds good together. "
                   "It is only a guide; nothing stops you from using the other notes.", {}, "music");
    connect(m_root, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { updateScale(); });
    connect(m_scale, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { updateScale(); });
}

void PianoPanel::updateScale() { m_keys->setScale(m_root->currentIndex(), scales()[size_t(m_scale->currentIndex())].mask); }
