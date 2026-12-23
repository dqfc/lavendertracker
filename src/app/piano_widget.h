// The on-screen piano. Shows which computer key plays which note, lights up
// while notes sound, and can be played with the mouse. It can also mark the
// notes of a scale, as a guide to what will sound right together.
#pragma once

#include <QSet>
#include <QWidget>

class Session;
class QComboBox;

class PianoKeyboard : public QWidget {
    Q_OBJECT
public:
    explicit PianoKeyboard(Session *session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {700, 84}; }
    QSize minimumSizeHint() const override { return {300, 70}; }
    void setScale(int root, unsigned mask) { m_root = root; m_scale = mask; update(); }

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    bool event(QEvent *e) override;

private:
    int whiteKeys() const;
    QRectF keyRect(int offset) const;          // semitones above the first key
    int offsetAt(const QPointF &p) const;
    void play(int offset);
    Session *m_session;
    QSet<int> m_down;
    int m_mouseNote = 0, m_root = 0;
    unsigned m_scale = 0;                      // bit per semitone; 0 = no scale
};

class PianoPanel : public QWidget {
    Q_OBJECT
public:
    explicit PianoPanel(Session *session, QWidget *parent = nullptr);

private:
    void updateScale();
    PianoKeyboard *m_keys;
    QComboBox *m_root, *m_scale;
};
