// The Helper: a panel that explains, in plain English, the cell under the
// cursor and whatever the mouse is pointing at.
#pragma once

#include "help.h"

#include <QWidget>

class QScrollArea;
class Commands;
class PatternView;
class Session;
class QLabel;
class QPushButton;
class QVBoxLayout;

class HelperPanel : public QWidget {
    Q_OBJECT
public:
    HelperPanel(Session *session, Commands *commands, PatternView *view, QWidget *parent = nullptr);
    // The tutorial puts its card at the top of this panel.
    void setTopCard(QWidget *card);
    void scrollToTop();
    void setPatternVisible(bool on);           // the cell part only fits there

signals:
    void manualRequested(const QString &page);
    void chooseEffectRequested();

private:
    void showCell();
    void showTopic(const Help::Topic &topic);
    void showKeys();
    Session *m_session;
    Commands *m_commands;
    PatternView *m_view;
    QVBoxLayout *m_box;
    QWidget *m_cellCard;
    QLabel *m_place, *m_cell, *m_topicTitle, *m_topicText, *m_keys;
    QPushButton *m_more, *m_choose;
    QString m_page;
    QScrollArea *m_scroll = nullptr;
};
