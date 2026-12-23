// Two helpers that write into the pattern for you: choosing an effect from a
// list with sliders, and building a chord from its name.
#pragma once

#include "../core/song.h"

#include <QDialog>
#include <vector>

struct EffectInfo;
class PatternView;
class Session;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QTreeWidget;
class ValueSlider;

class EffectChooser : public QDialog {
    Q_OBJECT
public:
    EffectChooser(Session *session, PatternView *view, QWidget *parent = nullptr);
    void select(const QString &effectId);

signals:
    void manualRequested(const QString &page);

protected:
    void done(int r) override;

private:
    void fillList(const QString &filter);
    void show(const EffectInfo *info, int param);
    void updateCode();
    void listen();
    int param() const;
    Session *m_session;
    PatternView *m_view;
    QLineEdit *m_search;
    QTreeWidget *m_tree;
    QLabel *m_name, *m_summary, *m_details, *m_code, *m_meaning;
    QWidget *m_fieldBox = nullptr;
    QFormLayout *m_fieldSlot;
    std::vector<ValueSlider *> m_sliders;
    QPushButton *m_ok, *m_listen;
    const EffectInfo *m_info = nullptr;
};

class ChordDialog : public QDialog {
    Q_OBJECT
public:
    ChordDialog(Session *session, PatternView *view, QWidget *parent = nullptr);

protected:
    void done(int r) override;

private:
    void listen();
    Session *m_session;
    PatternView *m_view;
    QListWidget *m_list;
    QLabel *m_about;
    QRadioButton *m_spread, *m_arpeggio;
    int m_root;
};
