#include "controls.h"

#include "piano_keys.h"
#include "session.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QVBoxLayout>

ValueSlider::ValueSlider(int min, int max, QWidget *parent, const QString &suffix) : QWidget(parent)
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setRange(min, max);
    m_slider->setPageStep(std::max(1, (max - min) / 8));
    m_slider->setMinimumWidth(70);
    m_spin = new QSpinBox(this);
    m_spin->setRange(min, max);
    m_spin->setSuffix(suffix);
    m_spin->setKeyboardTracking(false);
    row->addWidget(m_slider, 1);
    row->addWidget(m_spin);
    connect(m_slider, &QSlider::valueChanged, this, [this](int v) {
        const QSignalBlocker b(m_spin);
        m_spin->setValue(v);
        emit edited(v);
    });
    connect(m_spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        const QSignalBlocker b(m_slider);
        m_slider->setValue(v);
        emit edited(v);
    });
}

void ValueSlider::setValue(int v)
{
    const QSignalBlocker a(m_slider), b(m_spin);
    m_slider->setValue(v);
    m_spin->setValue(v);
}

WrapLayout::~WrapLayout()
{
    for (QLayoutItem *i : m_items) delete i;
}

QLayoutItem *WrapLayout::takeAt(int i)
{
    if (i < 0 || i >= count()) return nullptr;
    QLayoutItem *item = m_items[size_t(i)];
    m_items.erase(m_items.begin() + i);
    return item;
}

QSize WrapLayout::minimumSize() const
{
    QSize s;
    for (const QLayoutItem *i : m_items) s = s.expandedTo(i->minimumSize());
    return s;
}

int WrapLayout::arrange(const QRect &r, bool apply) const
{
    const int gap = std::max(0, spacing());
    int x = r.x(), y = r.y(), line = 0;
    for (QLayoutItem *i : m_items) {
        const QSize s = i->sizeHint();
        if (x > r.x() && x + s.width() > r.right() + 1) { x = r.x(); y += line + gap; line = 0; }
        if (apply) i->setGeometry({QPoint(x, y), s});
        x += s.width() + gap;
        line = std::max(line, s.height());
    }
    return y + line - r.y();
}

PianoKeyFilter::PianoKeyFilter(Session *session, QWidget *page) : QObject(page), m_session(session), m_page(page)
{
    qApp->installEventFilter(this);
}

bool PianoKeyFilter::eventFilter(QObject *o, QEvent *e)
{
    const auto type = e->type();
    if (type != QEvent::KeyPress && type != QEvent::KeyRelease && type != QEvent::ShortcutOverride) return false;
    auto *w = qobject_cast<QWidget *>(o);
    if (!w || w != qApp->focusWidget() || !(w == m_page || m_page->isAncestorOf(w))) return false;
    if (qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QPlainTextEdit *>(w)) return false;
    auto *k = static_cast<QKeyEvent *>(e);
    if (type == QEvent::KeyRelease) {
        if (!k->isAutoRepeat()) m_session->noteOff(PianoKeys::keyId(k));
        return PianoKeys::offsetFor(k) >= 0;
    }
    const int note = PianoKeys::noteFor(k, m_session->octave());
    if (!note) return false;
    if (type == QEvent::ShortcutOverride) { e->accept(); return true; }
    if (!k->isAutoRepeat()) m_session->noteOn(PianoKeys::keyId(k), note, instrument ? instrument() : -1, sample ? sample() : -1);
    return true;
}

QVBoxLayout *scrollingPage(QWidget *page)
{
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(page);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll);
    auto *inner = new QWidget(scroll);
    auto *box = new QVBoxLayout(inner);
    scroll->setWidget(inner);
    return box;
}
