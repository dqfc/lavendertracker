// The Mixer page (F5): one strip per channel, and the settings of the song.
#pragma once

#include <QWidget>
#include <vector>

class Session;
class ValueSlider;
class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QScrollArea;
class QSlider;
class QSpinBox;
class QToolButton;

class LevelBar : public QWidget {
    Q_OBJECT
public:
    explicit LevelBar(QWidget *parent = nullptr) : QWidget(parent) { setFixedWidth(8); }
    void setLevel(float v);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    float m_level = 0;
};

class ChannelStrip : public QWidget {
    Q_OBJECT
public:
    ChannelStrip(Session *session, int channel, QWidget *parent = nullptr);
    void refresh();
    void setLevel(float v) { m_level->setLevel(v); }

private:
    Session *m_session;
    int m_channel;
    QLabel *m_number;
    QLineEdit *m_name;
    QSlider *m_volume, *m_pan;
    QLabel *m_volumeText, *m_panText;
    QToolButton *m_mute, *m_solo;
    LevelBar *m_level;
};

class SongPage : public QWidget {
    Q_OBJECT
public:
    explicit SongPage(Session *session, QWidget *parent = nullptr);
    void setLevels(const std::vector<float> &levels);

signals:
    void message(const QString &text);

protected:
    void showEvent(QShowEvent *e) override;

private:
    void refresh();
    Session *m_session;
    std::vector<ChannelStrip *> m_strips;
    QScrollArea *m_scroll;
    QHBoxLayout *m_stripRow;
    QSpinBox *m_channels, *m_tempo, *m_speed, *m_beat, *m_bar;
    QLineEdit *m_title;
    QPlainTextEdit *m_notes;
    QLabel *m_bpm;
    ValueSlider *m_global, *m_mix, *m_width;
    QComboBox *m_slides;
    QCheckBox *m_oldFx, *m_compatG;
};
