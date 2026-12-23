#include "song_page.h"

#include "controls.h"
#include "help.h"
#include "session.h"
#include "theme.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

void LevelBar::setLevel(float v)
{
    if (std::abs(v - m_level) < 0.001f) return;
    m_level = v;
    update();
}

void LevelBar::paintEvent(QPaintEvent *)
{
    const Theme &t = Theme::current();
    QPainter p(this);
    p.fillRect(rect(), t.line);
    const int h = int(height() * std::min(1.0f, std::sqrt(m_level)));
    p.fillRect(0, height() - h, width(), h, m_level > 1.2f ? t.warn : t.good);
}

// ================================================================== strip ===

ChannelStrip::ChannelStrip(Session *session, int channel, QWidget *parent) : QWidget(parent), m_session(session), m_channel(channel)
{
    setFixedWidth(92);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(6, 6, 6, 6);
    box->setSpacing(5);
    m_number = new QLabel(QString::number(channel + 1), this);
    m_number->setAlignment(Qt::AlignCenter);
    m_name = new QLineEdit(this);
    m_name->setPlaceholderText("name");
    m_name->setAlignment(Qt::AlignCenter);
    m_name->setMaxLength(24);
    box->addWidget(m_number);
    box->addWidget(m_name);
    auto *faders = new QHBoxLayout;
    m_volume = new QSlider(Qt::Vertical, this);
    m_volume->setRange(0, 64);
    m_volume->setMinimumHeight(64);
    m_level = new LevelBar(this);
    faders->addStretch(1);
    faders->addWidget(m_volume);
    faders->addWidget(m_level);
    faders->addStretch(1);
    box->addLayout(faders, 1);
    m_volumeText = new QLabel(this);
    m_volumeText->setAlignment(Qt::AlignCenter);
    m_volumeText->setProperty("dim", true);
    box->addWidget(m_volumeText);
    m_pan = new QSlider(Qt::Horizontal, this);
    m_pan->setRange(0, 64);
    m_pan->setMinimumWidth(40);
    box->addWidget(m_pan);
    m_panText = new QLabel(this);
    m_panText->setAlignment(Qt::AlignCenter);
    m_panText->setProperty("dim", true);
    box->addWidget(m_panText);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(4);
    m_mute = new QToolButton(this);
    m_mute->setText("M");
    m_solo = new QToolButton(this);
    m_solo->setText("S");
    for (QToolButton *b : {m_mute, m_solo}) {
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        buttons->addWidget(b);
    }
    box->addLayout(buttons);

    const QString who = QString("channel %1").arg(channel + 1);
    Help::describe(m_name, "Channel name", "A name such as \"Drums\" or \"Bass\". It appears above the pattern and helps you find your way.", {}, "mixer");
    Help::describe(m_volume, "Volume of " + who, "How loud this channel is compared to the others. Mixing is mostly a matter of turning things down until everything can be heard.", {}, "mixer");
    Help::describe(m_level, "Level", "How loud the channel is at this moment.", {}, "mixer");
    Help::describe(m_pan, "Position of " + who, "Places the channel between the left and right speaker. Keep kick and bass in the middle and spread the rest a little.", {}, "mixer");
    Help::describe(m_mute, "Mute", "Silences this channel.", "mute", "mixer");
    Help::describe(m_solo, "Solo", "Plays only this channel. Click again to hear everything.", "solo", "mixer");

    const auto key = [channel](const char *what) { return QString("%1%2").arg(what).arg(channel); };
    connect(m_name, &QLineEdit::editingFinished, this, [this, channel] {
        const QString name = m_name->text().trimmed();
        if (channel >= m_session->song().numChannels() || name == m_session->song().channels[size_t(channel)].name) return;
        m_session->edit("Rename channel", ChangedSettings, [&](Song &s) { s.channels[size_t(channel)].name = name; });
    });
    connect(m_volume, &QSlider::valueChanged, this, [this, channel, key](int v) { m_session->edit("Channel volume", ChangedSettings, [&](Song &s) { s.channels[size_t(channel)].volume = v; }, key("cv")); });
    connect(m_pan, &QSlider::valueChanged, this, [this, channel, key](int v) {
        if (std::abs(v - 32) <= 1) v = 32;     // easy to find the middle
        m_session->edit("Channel position", ChangedSettings, [&](Song &s) { s.channels[size_t(channel)].panning = v; s.channels[size_t(channel)].surround = false; }, key("cp"));
    });
    connect(m_mute, &QToolButton::clicked, this, [this, channel](bool on) { m_session->tweak(ChangedSettings, [&](Song &s) { s.channels[size_t(channel)].muted = on; }); });
    connect(m_solo, &QToolButton::clicked, this, [this, channel](bool on) {
        m_session->tweak(ChangedSettings, [&](Song &s) { for (int i = 0; i < s.numChannels(); ++i) s.channels[size_t(i)].muted = on && i != channel; });
    });
    refresh();
}

void ChannelStrip::refresh()
{
    const Song &song = m_session->song();
    if (m_channel >= song.numChannels()) return;
    const ChannelInfo &c = song.channels[size_t(m_channel)];
    if (!m_name->hasFocus() && m_name->text() != c.name) { m_name->setText(c.name); m_name->setCursorPosition(0); }
    showValue(m_volume, c.volume);
    showValue(m_pan, c.panning);
    m_volumeText->setText(QString("%1%").arg(std::lround(c.volume * 100 / 64.0)));
    const int side = int(std::lround((c.panning - 32) * 100 / 32.0));
    m_panText->setText(c.surround ? "surround" : side == 0 ? "middle" : QString("%1 %2%").arg(side < 0 ? "left" : "right").arg(std::abs(side)));
    m_mute->setChecked(c.muted);
    bool solo = !c.muted && song.numChannels() > 1;
    for (int i = 0; i < song.numChannels(); ++i)
        if (i != m_channel && !song.channels[size_t(i)].muted) solo = false;
    m_solo->setChecked(solo);
}

// =================================================================== page ===

SongPage::SongPage(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    QVBoxLayout *box = scrollingPage(this);
    box->setContentsMargins(10, 8, 10, 8);
    box->setSpacing(8);

    auto *mixBox = new QGroupBox("Mixer", this);
    auto *mixLayout = new QVBoxLayout(mixBox);
    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel("Number of channels:", this));
    m_channels = new QSpinBox(this);
    m_channels->setRange(1, kMaxChannels);
    m_channels->setKeyboardTracking(false);
    top->addWidget(m_channels);
    top->addStretch(1);
    mixLayout->addLayout(top);
    QScrollArea *scroll = m_scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *inner = new QWidget(scroll);
    m_stripRow = new QHBoxLayout(inner);
    m_stripRow->setContentsMargins(0, 0, 0, 0);
    m_stripRow->setSpacing(4);
    m_stripRow->addStretch(1);
    scroll->setWidget(inner);
    mixLayout->addWidget(scroll, 1);
    box->addWidget(mixBox, 3);

    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    const auto group = [&](const QString &title, int stretch) {
        auto *g = new QGroupBox(title, this);
        auto *f = new QFormLayout(g);
        f->setVerticalSpacing(5);
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        row->addWidget(g, stretch);
        return f;
    };
    const auto spin = [&](int min, int max) {
        auto *s = new QSpinBox(this);
        s->setRange(min, max);
        s->setKeyboardTracking(false);
        return s;
    };
    QFormLayout *timing = group("Timing", 2);
    m_tempo = spin(32, 255);
    m_speed = spin(1, 31);
    m_beat = spin(1, 32);
    m_bar = spin(1, 192);
    m_bpm = new QLabel(this);
    m_bpm->setProperty("dim", true);
    timing->addRow("Tempo", m_tempo);
    timing->addRow("Ticks per row", m_speed);
    timing->addRow("Rows per beat", m_beat);
    timing->addRow("Rows per bar", m_bar);
    timing->addRow(m_bpm);

    QFormLayout *sound = group("Overall sound", 3);
    m_global = new ValueSlider(0, 128, this);
    m_mix = new ValueSlider(1, 128, this);
    m_width = new ValueSlider(0, 128, this);
    m_slides = new QComboBox(this);
    m_slides->addItems({"Even steps (recommended)", "Amiga style"});
    m_oldFx = new QCheckBox("Old effects", this);
    m_compatG = new QCheckBox("Separate glide memory", this);
    sound->addRow("Song volume", m_global);
    sound->addRow("Loudness", m_mix);
    sound->addRow("Stereo width", m_width);
    sound->addRow("Pitch slides", m_slides);
    auto *compat = new QHBoxLayout;
    compat->addWidget(m_oldFx);
    compat->addWidget(m_compatG);
    compat->addStretch(1);
    sound->addRow("For old songs", compat);

    QFormLayout *info = group("About this song", 3);
    m_title = new QLineEdit(this);
    m_title->setPlaceholderText("Untitled");
    m_notes = new QPlainTextEdit(this);
    m_notes->setPlaceholderText("Notes, credits, ideas...");
    m_notes->setMinimumHeight(70);
    m_notes->setTabChangesFocus(true);
    info->addRow("Title", m_title);
    info->addRow("Notes", m_notes);
    box->addLayout(row, 1);

    Help::describe(m_channels, "Number of channels", "How many notes can start at the same time, one per channel. Removing channels also removes the notes in them (undo brings them back).", {}, "mixer");
    Help::describe(m_tempo, "Tempo", "How fast the song plays. With 6 ticks per row and 4 rows per beat this is simply the number of beats per minute.", {}, "timing");
    Help::describe(m_speed, "Ticks per row", "Every row is divided into this many ticks. Fewer ticks play faster, but also give effects less time to move. 6 is standard; 3 gives a finer grid. Trackers call this the speed.", {}, "timing");
    Help::describe(m_beat, "Rows per beat", "Only changes the shading of the rows and the beats-per-minute display. 4 suits most music; use 3 for triplets.", {}, "timing");
    Help::describe(m_bar, "Rows per bar", "Where the strongest shading goes: normally 16 (four beats of four rows), or 12 for a waltz.", {}, "timing");
    Help::describe(m_global, "Song volume", "The volume the song starts with. Effects V and W can change it later on, for example to fade out.", {}, "mixer");
    Help::describe(m_mix, "Loudness", "How strongly the channels are added together. If the master meter turns red and it sounds rough, turn this down.", {}, "mixer");
    Help::describe(m_width, "Stereo width", "128 is full stereo, 0 puts everything in the middle.", {}, "mixer");
    Help::describe(m_slides, "Pitch slides", "\"Even steps\" makes pitch effects work the same for high and low notes. \"Amiga style\" copies the uneven slides of old computers, and is set automatically for songs that need it.", {}, "mixer");
    Help::describe(m_oldFx, "Old effects", "Makes a few effects behave as in very old trackers. Leave this off for new songs.", {}, "mixer");
    Help::describe(m_compatG, "Separate glide memory", "Normally the pitch effects E, F and G share one remembered value. This gives G its own. Called \"compatible Gxx\" in other trackers.", {}, "mixer");
    Help::describe(m_title, "Song title", "The name of your song. It is saved in the file and shown by music players.", {}, "files");
    Help::describe(m_notes, "Notes", "Free text that is saved with the song: credits, lyrics, or reminders to yourself.", {}, "files");

    connect(m_channels, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int n) {
        const int before = m_session->song().numChannels();
        int lost = 0;
        for (const auto &p : m_session->song().patterns)
            for (int r = 0; r < p->rows(); ++r) for (int c = n; c < p->channels(); ++c) lost += !p->at(r, c).isEmpty();
        m_session->edit("Number of channels", ChangedAll, [n](Song &s) { s.setNumChannels(n); }, "channels");
        if (n < before && lost) emit message(QString("%1 filled cells were in the removed channels. Undo brings them back.").arg(lost));
    });
    const auto bind = [&](QSpinBox *s, const QString &what, int Song::*field) {
        connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, what, field](int v) { m_session->edit(what, ChangedSettings, [&](Song &x) { x.*field = v; }, what); });
    };
    bind(m_tempo, "Tempo", &Song::tempo);
    bind(m_speed, "Ticks per row", &Song::speed);
    bind(m_beat, "Rows per beat", &Song::rowsPerBeat);
    bind(m_bar, "Rows per bar", &Song::rowsPerBar);
    const auto bindSlider = [&](ValueSlider *s, const QString &what, int Song::*field) {
        connect(s, &ValueSlider::edited, this, [this, what, field](int v) { m_session->edit(what, ChangedSettings, [&](Song &x) { x.*field = v; }, what); });
    };
    bindSlider(m_global, "Song volume", &Song::globalVolume);
    bindSlider(m_mix, "Loudness", &Song::mixVolume);
    bindSlider(m_width, "Stereo width", &Song::separation);
    connect(m_slides, QOverload<int>::of(&QComboBox::activated), this, [this](int v) { m_session->edit("Pitch slides", ChangedSettings, [v](Song &s) { s.linearSlides = v == 0; }); });
    connect(m_oldFx, &QCheckBox::toggled, this, [this](bool v) { m_session->edit("Old effects", ChangedSettings, [v](Song &s) { s.oldEffects = v; }); });
    connect(m_compatG, &QCheckBox::toggled, this, [this](bool v) { m_session->edit("Glide memory", ChangedSettings, [v](Song &s) { s.compatGxx = v; }); });
    connect(m_title, &QLineEdit::textEdited, this, [this](const QString &t) { m_session->edit("Song title", ChangedSettings, [&](Song &s) { s.title = t; }, "title"); });
    connect(m_notes, &QPlainTextEdit::textChanged, this, [this] {
        const QString t = m_notes->toPlainText();
        if (t != m_session->song().message) m_session->edit("Song notes", ChangedSettings, [&](Song &s) { s.message = t; }, "notes");
    });
    connect(session, &Session::songChanged, this, [this](unsigned c) { if (c & ChangedSettings) refresh(); });
    refresh();
}

void SongPage::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    // The real sizes of the strips are only known once they are on the screen.
    QTimer::singleShot(0, this, [this] {
        m_scroll->setMinimumHeight(m_scroll->widget()->minimumSizeHint().height() + m_scroll->horizontalScrollBar()->sizeHint().height() + 4);
    });
}

void SongPage::refresh()
{
    const Song &s = m_session->song();
    while (int(m_strips.size()) > s.numChannels()) { delete m_strips.back(); m_strips.pop_back(); }
    while (int(m_strips.size()) < s.numChannels()) {
        auto *strip = new ChannelStrip(m_session, int(m_strips.size()), this);
        m_stripRow->insertWidget(int(m_strips.size()), strip);
        m_strips.push_back(strip);
    }
    for (ChannelStrip *c : m_strips) c->refresh();
    showValue(m_channels, s.numChannels());
    showValue(m_tempo, s.tempo);
    showValue(m_speed, s.speed);
    showValue(m_beat, s.rowsPerBeat);
    showValue(m_bar, s.rowsPerBar);
    m_bpm->setText(QString("%1 beats per minute\n%2 ms per row").arg(s.bpm(), 0, 'f', s.bpm() == std::floor(s.bpm()) ? 0 : 1).arg(std::lround(2500.0 / s.tempo * s.speed)));
    m_global->setValue(s.globalVolume);
    m_mix->setValue(s.mixVolume);
    m_width->setValue(s.separation);
    showValue(m_slides, s.linearSlides ? 0 : 1);
    { const QSignalBlocker a(m_oldFx), b(m_compatG); m_oldFx->setChecked(s.oldEffects); m_compatG->setChecked(s.compatGxx); }
    if (m_title->text() != s.title) m_title->setText(s.title);
    if (m_notes->toPlainText() != s.message) { const QSignalBlocker b(m_notes); m_notes->setPlainText(s.message); }
}

void SongPage::setLevels(const std::vector<float> &levels)
{
    for (size_t i = 0; i < m_strips.size(); ++i) m_strips[i]->setLevel(i < levels.size() ? levels[i] : 0);
}
