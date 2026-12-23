// The pattern editor: the grid in which songs are written.
#pragma once

#include "../core/song.h"

#include <QAbstractScrollArea>
#include <vector>

class Commands;
class Session;

// The five parts of a cell the cursor can stand on.
enum Field { NoteField, InstrumentField, VolumeField, EffectField_, ParamField, kFields };

class PatternView : public QAbstractScrollArea {
    Q_OBJECT
public:
    PatternView(Session *session, Commands *commands, QWidget *parent = nullptr);

    int row() const { return m_row; }
    int channel() const { return m_col / kFields; }
    Field field() const { return Field(m_col % kFields); }
    void setCursor(int row, int channel, Field field, bool extend = false);
    const Cell &cellUnderCursor() const;
    bool hasSelection() const { return m_selecting; }
    QString selectionText() const;             // "4 rows x 2 channels"
    // The area of a channel's header or of one cell, for the tutorial.
    QRect cellRect(int row, int channel) const;

    void setPlayRow(int row);                  // -1 when nothing plays here
    void setFollowing(bool on);
    void setLevels(const std::vector<float> &levels);

public slots:
    // --- moving about ---
    void moveRows(int delta, bool extend = false);
    void moveFields(int delta, bool extend = false);
    void moveChannels(int delta);
    void moveToRow(int row, bool extend = false);
    void clearSelection();
    void selectAll();                          // first the channel, then all
    // --- editing; all work on the selection, or on the cursor if there is none
    void cut();
    void copy();
    void paste(bool onlyEmpty = false);
    void duplicateSelection();
    void clearCells();                         // Delete
    void eraseBack();                          // Backspace
    void insertRow(bool allChannels);
    void removeRow(bool allChannels);
    void insertSpecialNote(int note);
    void nudge(int direction, bool big);
    void interpolate();
    void applyInstrument();
    void humanize();
    void scaleVolumes(int percent);
    void stretch(bool longer);
    void repeatEvery(int rows);
    void addEcho(int delayRows, int percent);
    void insertChord(const std::vector<int> &intervals, bool asArpeggio);
    void setEffect(char letter, int param);    // written by the effect chooser
    void setVolume(VolCmd cmd, int value);
    void zoom(int delta);                      // 0 resets

signals:
    void cursorMoved();
    void userMoved();                          // by keyboard or mouse
    void message(const QString &text);         // for the status bar
    void menuRequested(const QPoint &globalPos);
    void chooserRequested();                   // double click on an effect
    void renameChannelRequested(int channel);

protected:
    bool event(QEvent *e) override;
    bool viewportEvent(QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    struct Block { int row0, row1, col0, col1; };  // inclusive; col = channel * kFields + field
    struct Hit { enum { Nothing, Cells, Name, Mute, Solo } where = Nothing; int row = 0, col = 0; };

    const Pattern &pattern() const;
    Block block() const;                       // the selection, or the cursor's cell
    void edit(const QString &what, const std::function<void(Pattern &)> &f, const QString &mergeKey = {});
    bool needsSelection(const QString &what);
    bool canWrite();
    void setBlockSelection(int row0, int col0, int row1, int col1);
    void advance();
    bool wantsKey(const QKeyEvent *e) const;
    bool typeNote(QKeyEvent *e);
    bool typeData(QKeyEvent *e);
    int liveRow() const;                       // where a note lands while playing
    void ensureCursorVisible();
    void updateMetrics();
    void updateScrollBars();
    Hit hitTest(const QPoint &pos) const;
    QRect muteRect(int channel) const;
    QRect soloRect(int channel) const;
    int channelX(int channel) const { return m_gutter + channel * m_channelW - m_scrollX; }
    int rowY(int row) const { return m_header + (row - m_top) * m_rowH; }
    int visibleRows() const;
    void toggleMute(int channel);
    void toggleSolo(int channel);
    QString tooltipFor(const Hit &hit) const;

    Session *m_session;
    Commands *m_commands;
    int m_row = 0, m_col = 0;
    bool m_selecting = false;
    int m_anchorRow = 0, m_anchorCol = 0;
    bool m_effectJustTyped = false;            // go back to the letter on Up/Down
    int m_playRow = -1;
    bool m_following = false, m_dragging = false;
    std::vector<float> m_levels;

    QFont m_font;
    int m_charW = 8, m_rowH = 16, m_header = 48, m_gutter = 40, m_channelW = 110;
    int m_fieldX[kFields] = {}, m_fieldW[kFields] = {};
    int m_top = 0, m_scrollX = 0;
};
