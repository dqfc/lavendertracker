// The Instrument page (F4): how a sound behaves when it is played, which is
// mostly a matter of envelopes.
#pragma once

#include "../core/song.h"

#include <QWidget>
#include <functional>

class Session;
class ValueSlider;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTabBar;

// The editable line graph.
class EnvelopeView : public QWidget {
    Q_OBJECT
public:
    explicit EnvelopeView(QWidget *parent = nullptr);
    // centred: values run from -32 to 32 instead of 0 to 64.
    void setEnvelope(const Envelope &e, bool centred, double secondsPerTick, const QString &topText, const QString &bottomText);
    void setPlayTick(int tick);
    int current() const { return m_current; }
    void removeCurrent();
    QSize sizeHint() const override { return {600, 220}; }

signals:
    void changed(const Envelope &e);
    void currentChanged();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QRectF area() const;
    QPointF toScreen(const EnvPoint &p) const;
    EnvPoint fromScreen(const QPointF &p) const;
    int pointAt(const QPointF &p) const;
    Envelope m_env;
    bool m_centred = false, m_dragging = false;
    double m_seconds = 0.02;
    QString m_top, m_bottom;
    int m_span = 100, m_current = -1, m_play = -1;
};

class InstrumentPage : public QWidget {
    Q_OBJECT
public:
    explicit InstrumentPage(Session *session, QWidget *parent = nullptr);
    void tick();

signals:
    void message(const QString &text);

private:
    void refresh();
    void edit(const QString &what, const std::function<void(Instrument &)> &f, const QString &mergeKey = {});
    const Envelope &envelopeOf(const Instrument &ins) const;
    void editEnvelope(const QString &what, const std::function<void(Envelope &)> &f, const QString &mergeKey = {});
    void applyPreset(int index);
    void openKeyMap();

    Session *m_session;
    QWidget *m_body;
    QLabel *m_empty, *m_about, *m_fadeText, *m_keyMapText;
    QTabBar *m_which;
    EnvelopeView *m_view;
    QCheckBox *m_on, *m_sustain, *m_loop, *m_carry, *m_isFilter, *m_filterOn, *m_usePan;
    QSpinBox *m_susPoint, *m_loopStart, *m_loopEnd;
    QComboBox *m_presets, *m_nna, *m_dupCheck, *m_dupAction;
    ValueSlider *m_fade, *m_volume, *m_pan, *m_cutoff, *m_resonance, *m_randVol, *m_randPan;
    QPushButton *m_keyMap;
};
