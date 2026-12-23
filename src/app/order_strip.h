// The song order: a row of blocks, played from left to right. Each block is one
// use of a pattern; the same pattern may appear many times.
#pragma once

#include <QWidget>

class Session;

class OrderStrip : public QWidget {
    Q_OBJECT
public:
    explicit OrderStrip(Session *session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {400, kHeight}; }
    QSize minimumSizeHint() const override { return {200, kHeight}; }
    void setPlayOrder(int order);

public slots:
    void addNewPattern();                      // an empty pattern after this one
    void duplicatePattern();                   // a copy, to change a little
    void repeatPattern();                      // the same pattern once more
    void removeBlock();
    void renamePattern();
    void changePattern(int delta);             // show a different one in this block
    void moveBlock(int delta);
    void resizePattern();

signals:
    void message(const QString &text);

protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    static constexpr int kHeight = 54, kBlockW = 104, kGap = 5;
    QRect blockRect(int i) const;
    int blockAt(const QPoint &p) const;
    void showCurrent();
    void scrollTo(int x);

    Session *m_session;
    int m_scroll = 0, m_playOrder = -1;
    int m_pressed = -1, m_dropAt = -1;
    QPoint m_pressPos;
};
