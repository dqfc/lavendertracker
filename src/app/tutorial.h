// The guided tour: builds a first beat together with the user. Each step
// explains one thing, outlines where to look and notices by itself when it has
// been done.
#pragma once

#include <QFrame>
#include <QPointer>
#include <QRect>
#include <functional>
#include <vector>

class Commands;
class PatternView;
class Session;
class QLabel;
class QPushButton;
class QTimer;

struct TutorialStep {
    QString title, text;
    std::function<bool()> done;                // empty: the user clicks Next
    std::function<QRect()> where;              // what to outline, in window coordinates
};

// A pulsing outline drawn on top of the main window.
class Spotlight : public QWidget {
    Q_OBJECT
public:
    explicit Spotlight(QWidget *window);
    void setTarget(const QRect &r);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    double m_phase = 0;
};

class Tutorial : public QFrame {
    Q_OBJECT
public:
    Tutorial(QWidget *window, QWidget *parent = nullptr);
    void setSteps(std::vector<TutorialStep> steps) { m_steps = std::move(steps); }
    void start();
    void stop();
    bool isRunning() const { return m_index >= 0; }
    int index() const { return m_index; }
    // How long to show "Well done!" before moving on, in tenths of a second.
    void setPause(int tenths) { m_pause = tenths; }

signals:
    void finished();
    void stepShown();

private:
    void show(int index);
    void poll();
    std::vector<TutorialStep> m_steps;
    int m_index = -1, m_doneFor = 0, m_pause = 13;
    QLabel *m_title, *m_text, *m_state;
    QPushButton *m_next, *m_back, *m_end;
    Spotlight *m_spotlight;
    QTimer *m_timer;
};
