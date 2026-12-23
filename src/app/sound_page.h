// The Sound page (F3): looking at and editing the recording behind an
// instrument.
#pragma once

#include "../core/song.h"

#include <QWidget>
#include <functional>

class Session;
class ValueSlider;
class QComboBox;
class QCheckBox;
class QLabel;
class QScrollBar;
class QSpinBox;
class QToolButton;

// The picture of the sound wave.
class WaveView : public QWidget {
    Q_OBJECT
public:
    explicit WaveView(QWidget *parent = nullptr);
    void setSample(const Sample &s);           // empty for "nothing here"
    void setPlayPositions(double frame);
    void setDrawing(bool on);
    int selStart() const { return std::min(m_selA, m_selB); }
    int selEnd() const { return std::max(m_selA, m_selB); }
    bool hasSelection() const { return m_selA != m_selB; }
    void select(int from, int to);
    void zoomBy(double factor, int aroundFrame = -1);
    void showAll();
    void showSelection();
    double framesPerPixel() const { return m_fpp; }
    double firstFrame() const { return m_first; }
    void scrollTo(double frame);
    QSize sizeHint() const override { return {600, 240}; }

signals:
    void selectionChanged();
    void viewChanged();
    void loopDragged(bool sustain, int start, int end, bool finished);
    void drawn(const std::vector<QPoint> &stroke);  // x: frame, y: value

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void resizeEvent(QResizeEvent *) override;

private:
    enum Handle { None, LoopStart, LoopEnd, SustainStart, SustainEnd };
    double xOf(double frame) const { return (frame - m_first) / m_fpp; }
    int frameAt(double x) const;
    Handle handleAt(const QPoint &p) const;
    void fit();
    Sample m_sample;
    double m_first = 0, m_fpp = 1, m_play = -1;
    int m_selA = 0, m_selB = 0;
    bool m_selecting = false, m_drawing = false;
    bool m_all = true;                         // stay zoomed out when resized
    Handle m_drag = None;
    std::vector<QPoint> m_stroke;
};

class SoundPage : public QWidget {
    Q_OBJECT
public:
    explicit SoundPage(Session *session, QWidget *parent = nullptr);
    void tick();                               // called regularly while visible

public slots:
    void cut();
    void copy();
    void paste();
    void removeSelection();
    void selectAll();
    void playSelection();
    void loadSample(bool asNew);
    void addSampleFiles(const QStringList &paths, bool asNew);

signals:
    void message(const QString &text);

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    void refresh();
    // Change the current sample; f gets a private copy to work on.
    void edit(const QString &what, const std::function<void(Sample &)> &f, const QString &mergeKey = {});
    // Run an operation on the selection, or on everything without one.
    void process(const QString &what, const std::function<SampleDataPtr(const SampleData &, int, int)> &f);
    bool range(int &from, int &to) const;
    void saveWav();
    void detectPitch();
    void drawStroke(const std::vector<QPoint> &stroke);
    void setLoop(bool sustain, const Loop &loop, const QString &mergeKey = {});

    Session *m_session;
    WaveView *m_wave;
    QScrollBar *m_scroll;
    QComboBox *m_samples;
    QLabel *m_info, *m_empty;
    QWidget *m_tools, *m_settings;
    QToolButton *m_draw;
    QComboBox *m_loopMode, *m_susMode, *m_vibWave;
    QSpinBox *m_loopStart, *m_loopEnd, *m_susStart, *m_susEnd, *m_rate;
    ValueSlider *m_volume, *m_global, *m_pan, *m_vibSpeed, *m_vibDepth, *m_vibRate;
    QCheckBox *m_usePan;
    SampleDataPtr m_clip;
    int m_shownInstrument = -1, m_shownSample = -1;
};
