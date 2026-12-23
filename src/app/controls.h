// Small building blocks shared by the pages.
#pragma once

#include <QComboBox>
#include <QLayout>
#include <QSlider>
#include <QSpinBox>
#include <QWidget>
#include <functional>
#include <vector>

class QVBoxLayout;

// A slider and a number box that always show the same value. edited() is only
// emitted for changes made by the user, never for setValue().
class ValueSlider : public QWidget {
    Q_OBJECT
public:
    ValueSlider(int min, int max, QWidget *parent = nullptr, const QString &suffix = {});
    int value() const { return m_spin->value(); }
    void setValue(int v);
    QSpinBox *spin() { return m_spin; }

signals:
    void edited(int value);

private:
    QSlider *m_slider;
    QSpinBox *m_spin;
};

// Set a control's value without triggering its change signal.
template <class W, class V> void showValue(W *w, V v)
{
    const QSignalBlocker block(w);
    if constexpr (std::is_same_v<W, QComboBox>) w->setCurrentIndex(v);
    else w->setValue(v);
}

// The layout to fill a page with. On a small screen the page can be scrolled.
QVBoxLayout *scrollingPage(QWidget *page);

// Puts widgets next to each other and continues on a new line when it is full.
class WrapLayout : public QLayout {
public:
    explicit WrapLayout(QWidget *parent) : QLayout(parent) {}
    ~WrapLayout() override;
    void addItem(QLayoutItem *item) override { m_items.push_back(item); }
    int count() const override { return int(m_items.size()); }
    QLayoutItem *itemAt(int i) const override { return i >= 0 && i < count() ? m_items[size_t(i)] : nullptr; }
    QLayoutItem *takeAt(int i) override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange({0, 0, width, 0}, false); }
    void setGeometry(const QRect &r) override { QLayout::setGeometry(r); arrange(r, true); }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override;

private:
    int arrange(const QRect &r, bool apply) const;   // returns the height
    std::vector<QLayoutItem *> m_items;
};

// The piano keys also work on pages that have no use for letter keys. Install
// this on a page to play notes there; text and number boxes are left alone.
class Session;
class PianoKeyFilter : public QObject {
    Q_OBJECT
public:
    PianoKeyFilter(Session *session, QWidget *page);
    // Which sample to play; -1 lets the instrument's key map decide.
    std::function<int()> sample;
    // Which instrument to play; -1 for the selected one.
    std::function<int()> instrument;

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    Session *m_session;
    QWidget *m_page;
};
