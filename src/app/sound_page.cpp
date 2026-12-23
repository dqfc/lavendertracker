#include "sound_page.h"

#include "../core/sample_ops.h"
#include "../io/files.h"
#include "controls.h"
#include "help.h"
#include "session.h"
#include "theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

static constexpr double kMiddleC = 261.6256;

SoundPage::SoundPage(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    setAcceptDrops(true);
    QVBoxLayout *box = scrollingPage(this);
    box->setContentsMargins(10, 8, 10, 8);
    box->setSpacing(6);

    // --- top line: which sample, and what it is ---
    auto *top = new QHBoxLayout;
    auto *label = new QLabel("Sample:", this);
    m_samples = new QComboBox(this);
    m_samples->setMinimumWidth(190);
    const auto button = [this](QLayout *row, const QString &text, const QString &title, const QString &help, const std::function<void()> &run, const QString &icon = {}) {
        auto *b = new QToolButton(this);
        b->setText(text);
        if (!icon.isEmpty()) { b->setIcon(makeIcon(icon)); b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon); }
        b->setFocusPolicy(Qt::NoFocus);
        Help::describe(b, title, help, {}, "sound-page");
        connect(b, &QToolButton::clicked, this, [run] { run(); });
        row->addWidget(b);
        return b;
    };
    top->addWidget(label);
    top->addWidget(m_samples);
    button(top, "Load", "Load a sound file", "Replaces this sample with a file from your computer. WAV always works; MP3, FLAC, OGG and others work if the free program ffmpeg is installed. "
           "You can also drop a file onto this page.", [this] { loadSample(false); }, "open");
    button(top, "Save", "Save as a WAV file", "Writes this sample to a WAV file, to use it in another program.", [this] { saveWav(); }, "save");
    button(top, "", "Add another sample", "An instrument can hold several samples, for example one per drum. Use the key map on the Instrument page to choose which keys play which one.",
           [this] { loadSample(true); }, "add");
    button(top, "", "Remove this sample", "Takes the shown sample out of the instrument.", [this] {
        const int number = m_session->instrument(), index = m_session->sample();
        if (!m_session->currentSample()) return;
        m_session->edit("Remove sample", ChangedInstruments, [&](Song &s) {
            Instrument &ins = s.editInstrument(number);
            ins.samples.erase(ins.samples.begin() + index);
            for (KeyMapEntry &k : ins.keymap) if (k.sample > index) --k.sample; else if (k.sample == index) k.sample = 0;
        });
    }, "remove");
    top->addStretch(1);
    m_info = new QLabel(this);
    m_info->setProperty("dim", true);
    top->addWidget(m_info);
    box->addLayout(top);

    // --- tools ---
    m_tools = new QWidget(this);
    auto *tools = new WrapLayout(m_tools);
    tools->setContentsMargins(0, 0, 0, 0);
    tools->setSpacing(4);
    const QString scope = " Works on the selected part, or on the whole sound if nothing is selected.";
    button(tools, "Play", "Play", "Plays the selected part, or the whole sound, at its original pitch. The piano keys play it at other pitches.", [this] { playSelection(); }, "play-song");
    button(tools, "Keep only this", "Keep only the selection", "Throws away everything outside the selected part (also called crop or trim). The usual first step with a fresh recording.", [this] {
        int a, b;
        if (!m_wave->hasSelection() || !range(a, b)) { emit message("Drag over the part you want to keep first."); return; }
        edit("Keep only the selection", [&](Sample &s) {
            s.data = SampleOps::crop(*s.data, a, b);
            for (Loop *l : {&s.loop, &s.sustain}) { l->start -= a; l->end -= a; }
            s.clampLoops();
        });
        m_wave->showAll();
    });
    button(tools, "Fade in", "Fade in", "Starts silent and grows to full loudness." + scope, [this] {
        process("Fade in", [](const SampleData &d, int a, int b) { return SampleOps::gain(d, a, b, 0, 1); }); });
    button(tools, "Fade out", "Fade out", "Dies away to silence. Put a short one at the end of a sound to get rid of a click." + scope, [this] {
        process("Fade out", [](const SampleData &d, int a, int b) { return SampleOps::gain(d, a, b, 1, 0); }); });
    button(tools, "Louder", "Louder", "Raises the volume by a quarter. Going past full scale flattens the peaks, which sounds harsh." + scope, [this] {
        process("Louder", [](const SampleData &d, int a, int b) { return SampleOps::gain(d, a, b, 1.25, 1.25); }); });
    button(tools, "Quieter", "Quieter", "Lowers the volume by a fifth." + scope, [this] {
        process("Quieter", [](const SampleData &d, int a, int b) { return SampleOps::gain(d, a, b, 0.8, 0.8); }); });
    button(tools, "Normalize", "Normalize", "Makes it as loud as it can be without distorting." + scope, [this] {
        process("Normalize", [](const SampleData &d, int a, int b) { return SampleOps::normalize(d, a, b); }); });
    button(tools, "Reverse", "Reverse", "Plays it backwards. Try it on a cymbal." + scope, [this] {
        process("Reverse", [](const SampleData &d, int a, int b) { return SampleOps::reverse(d, a, b); }); });
    auto *more = new QToolButton(this);
    more->setText("More");
    more->setIcon(makeIcon("down"));
    more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more->setPopupMode(QToolButton::InstantPopup);
    more->setFocusPolicy(Qt::NoFocus);
    Help::describe(more, "More tools", "Less common ways to change the sound.", {}, "sound-page");
    auto *menu = new QMenu(more);
    menu->setToolTipsVisible(true);
    menu->addAction("Silence the selection", this, [this] { process("Silence", [](const SampleData &d, int a, int b) { return SampleOps::silence(d, a, b); }); })
        ->setToolTip("Replaces the selected part with silence, keeping the length.");
    menu->addAction("Convert to mono", this, [this] { edit("Convert to mono", [](Sample &s) { s.data = SampleOps::toMono(*s.data); }); })
        ->setToolTip("Merges left and right. Saves space; most drums and basses do not need stereo.");
    menu->addAction("Centre the wave", this, [this] { edit("Centre the wave", [](Sample &s) { s.data = SampleOps::removeDcOffset(*s.data); }); })
        ->setToolTip("Some recordings sit slightly above or below the middle line, which causes clicks. This fixes it.");
    menu->addAction("New blank wave to draw", this, [this] {
        const int number = m_session->instrument();
        if (!number) return;
        m_session->edit("New blank wave", ChangedInstruments, [&](Song &s) {
            Instrument &ins = s.editInstrument(number);
            Sample smp;
            smp.name = "Drawn wave";
            std::vector<double> wave(168);
            for (size_t i = 0; i < wave.size(); ++i) wave[i] = 0.7 * std::sin(i * 2 * 3.14159265 / double(wave.size()));
            smp.data = SampleOps::fromFloats(wave);
            smp.c5speed = int(std::lround(168 * kMiddleC));
            smp.loop = {LoopMode::Forward, 0, 168};
            smp.sustain.end = 168;
            if (m_session->sample() < int(ins.samples.size())) ins.samples[size_t(m_session->sample())] = smp;
            else ins.samples.push_back(smp);
        });
        m_draw->setChecked(true);
        emit message("One cycle of a wave, repeated for ever. Draw on it with the mouse and hold a piano key to hear it change.");
    })->setToolTip("Replaces this sample with a single wave shape that you can redraw by hand: the simplest kind of synthesizer.");
    more->setMenu(menu);
    tools->addWidget(more);
    m_draw = button(tools, "Draw", "Draw with the mouse", "While this is on, dragging changes the wave itself instead of selecting. Zoom in first (mouse wheel) to repair a click by hand.", [] {}, "write");
    m_draw->setCheckable(true);
    button(tools, "All", "Show everything", "Zooms out to show the whole sound.", [this] { m_wave->showAll(); });
    button(tools, "Zoom to selection", "Zoom to selection", "Fills the view with the selected part. The mouse wheel also zooms, around the pointer.", [this] { m_wave->showSelection(); });
    box->addWidget(m_tools);

    // --- the wave ---
    m_wave = new WaveView(this);
    Help::describe(m_wave, "The sound wave", "Time runs from left to right, loudness is the height. Drag to select a part, double-click to select everything, use the mouse wheel to zoom. "
                   "The green and orange flags mark loops and can be dragged.", {}, "sound-page");
    box->addWidget(m_wave, 1);
    m_scroll = new QScrollBar(Qt::Horizontal, this);
    Help::describe(m_scroll, "Scroll the wave", "Moves along the sound when it is zoomed in. Shift and the mouse wheel do the same.");
    box->addWidget(m_scroll);
    m_empty = new QLabel(this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    box->addWidget(m_empty, 1);

    // --- settings ---
    m_settings = new QWidget(this);
    auto *row = new QHBoxLayout(m_settings);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);

    const auto group = [&](const QString &title) {
        auto *g = new QGroupBox(title, m_settings);
        auto *f = new QFormLayout(g);
        f->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        f->setVerticalSpacing(5);
        row->addWidget(g, 1);
        return f;
    };
    const auto spin = [&](int min, int max) {
        auto *s = new QSpinBox(m_settings);
        s->setRange(min, max);
        s->setKeyboardTracking(false);
        s->setGroupSeparatorShown(true);
        return s;
    };

    QFormLayout *loops = group("Loop (make it last)");
    m_loopMode = new QComboBox(m_settings);
    m_loopMode->addItems({"Off: play once", "Repeat", "Back and forth"});
    m_loopStart = spin(0, 0x7FFFFFF);
    m_loopEnd = spin(0, 0x7FFFFFF);
    m_susMode = new QComboBox(m_settings);
    m_susMode->addItems({"Off", "Repeat", "Back and forth"});
    m_susStart = spin(0, 0x7FFFFFF);
    m_susEnd = spin(0, 0x7FFFFFF);
    loops->addRow("Loop", m_loopMode);
    auto *points = new QHBoxLayout;
    points->addWidget(m_loopStart);
    points->addWidget(new QLabel("to"));
    points->addWidget(m_loopEnd);
    loops->addRow("From", points);
    auto *helpers = new QHBoxLayout;
    helpers->setSpacing(4);
    button(helpers, "Use selection", "Loop the selection", "Makes the selected part repeat. For a steady tone, select a few waves from the middle of the sound.", [this] {
        if (!m_wave->hasSelection()) { emit message("Drag over the part that should repeat first."); return; }
        const Sample *s = m_session->currentSample();
        if (s) setLoop(false, {s->loop.mode == LoopMode::PingPong ? LoopMode::PingPong : LoopMode::Forward, m_wave->selStart(), m_wave->selEnd()});
    });
    button(helpers, "Snap", "Snap to quiet points", "Moves both ends of the loop to the nearest place where the wave crosses the middle line. That removes most clicks.", [this] {
        const Sample *s = m_session->currentSample();
        if (!s || !s->loop.active()) { emit message("Switch the loop on first."); return; }
        Loop l = s->loop;
        l.start = SampleOps::nearestZeroCrossing(*s->data, l.start, 2000);
        l.end = SampleOps::nearestZeroCrossing(*s->data, l.end, 2000);
        if (l.end > l.start) setLoop(false, l);
    });
    button(helpers, "Smooth", "Smooth the seam", "Blends the sound just before the loop into its end, so that you cannot hear where it starts again. Good for pads and strings.", [this] {
        const Sample *s = m_session->currentSample();
        if (!s || !s->loop.active()) { emit message("Switch the loop on first."); return; }
        const Loop l = s->loop;
        const int length = std::min(l.start, (l.end - l.start) / 2);
        if (length < 16) { emit message("Smoothing needs some sound before the loop start. Move the start a little to the right."); return; }
        edit("Smooth the seam", [&](Sample &smp) { smp.data = SampleOps::crossfadeLoop(*smp.data, l, length); });
    });
    loops->addRow(helpers);
    loops->addRow("While held", m_susMode);
    auto *susPoints = new QHBoxLayout;
    susPoints->addWidget(m_susStart);
    susPoints->addWidget(new QLabel("to"));
    susPoints->addWidget(m_susEnd);
    loops->addRow("From", susPoints);
    Help::describe(m_loopMode, "Loop", "Repeats a part of the sound for as long as the note plays, so a short recording can hold a long note. \"Back and forth\" plays it alternately forwards and backwards.", {}, "sound-page");
    Help::describe(m_loopStart, "Loop start", "Where the repeated part begins. You can also drag the green flag in the picture.", {}, "sound-page");
    Help::describe(m_loopEnd, "Loop end", "Where the repeated part ends and jumps back to the start.", {}, "sound-page");
    Help::describe(m_susMode, "Loop while held", "A second loop that only runs until the note is released (note off). Then the rest of the sound plays. Leave it off unless you need it.", {}, "sound-page");
    Help::describe(m_susStart, "Held loop start", "Where the loop used while the note is held begins (orange flag).", {}, "sound-page");
    Help::describe(m_susEnd, "Held loop end", "Where the loop used while the note is held ends (orange flag).", {}, "sound-page");

    QFormLayout *tune = group("Tuning and level");
    m_rate = spin(100, 10000000);
    m_rate->setSuffix(" Hz");
    tune->addRow("Speed at C-5", m_rate);
    auto *tuneRow = new QHBoxLayout;
    tuneRow->setSpacing(4);
    const auto shift = [this](double semitones) {
        return [this, semitones] { edit("Tune", [&](Sample &s) { s.c5speed = int(std::clamp(std::lround(s.c5speed * std::pow(2.0, semitones / 12)), 100L, 10000000L)); }, "tune"); };
    };
    button(tuneRow, "-1", "One semitone lower", "Lowers the pitch of the whole sound by one semitone (one piano key).", shift(-1));
    button(tuneRow, "+1", "One semitone higher", "Raises the pitch of the whole sound by one semitone (one piano key).", shift(1));
    button(tuneRow, "Tune automatically", "Tune automatically", "Listens to the sound, works out its pitch and corrects it, so that C on the piano really is a C and it fits with your other instruments. Needs a clear tone; not for drums or chords.",
           [this] { detectPitch(); });
    tune->addRow(tuneRow);
    m_volume = new ValueSlider(0, 64, m_settings);
    m_global = new ValueSlider(0, 64, m_settings);
    m_pan = new ValueSlider(0, 64, m_settings);
    m_usePan = new QCheckBox("Position", m_settings);
    tune->addRow("Note volume", m_volume);
    tune->addRow("Overall level", m_global);
    tune->addRow(m_usePan, m_pan);
    Help::describe(m_rate, "Speed at C-5", "How fast the recording is played for the note C-5, and with it the pitch. Usually the rate it was recorded at, such as 44100. A higher number raises the pitch.", {}, "sound-page");
    Help::describe(m_volume, "Note volume", "The volume a note gets when its volume column is left empty.", {}, "sound-page");
    Help::describe(m_global, "Overall level", "Makes this sample louder or quieter everywhere, on top of all other volumes. Use it to balance several samples of one instrument.", {}, "sound-page");
    Help::describe(m_usePan, "Use its own position", "Tick this to always start the sound at a certain place between left and right. Otherwise the channel decides.", {}, "sound-page");
    Help::describe(m_pan, "Position", "0 is left, 32 the middle, 64 right.", {}, "sound-page");

    QFormLayout *vib = group("Automatic vibrato");
    m_vibDepth = new ValueSlider(0, 64, m_settings);
    m_vibSpeed = new ValueSlider(0, 64, m_settings);
    m_vibRate = new ValueSlider(0, 255, m_settings);
    m_vibWave = new QComboBox(m_settings);
    m_vibWave->addItems({"Smooth", "Falling", "Square", "Random"});
    vib->addRow("Depth", m_vibDepth);
    vib->addRow("Speed", m_vibSpeed);
    vib->addRow("Ease in", m_vibRate);
    vib->addRow("Shape", m_vibWave);
    Help::describe(m_vibDepth, "Vibrato depth", "A gentle wobble in pitch on every note, without writing any effects. 0 switches it off; 5 to 10 sounds natural.", {}, "sound-page");
    Help::describe(m_vibSpeed, "Vibrato speed", "How fast the pitch wobbles. Around 12 is typical for strings and voices.", {}, "sound-page");
    Help::describe(m_vibRate, "Vibrato ease-in", "How quickly the wobble builds up after the note starts. Low values start plain and slowly add vibrato, as players do. 0 starts at full depth.", {}, "sound-page");
    Help::describe(m_vibWave, "Vibrato shape", "The path the pitch follows. Smooth is the natural choice.", {}, "sound-page");
    box->addWidget(m_settings);

    Help::describe(m_samples, "Sample", "The recordings inside the selected instrument. Most instruments have just one.", {}, "sound-page");

    // --- wiring ---
    connect(m_samples, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int i) { m_session->setSample(i); });
    connect(m_wave, &WaveView::viewChanged, this, [this] {
        const Sample *s = m_session->currentSample();
        if (!s) return;
        const QSignalBlocker b(m_scroll);
        const int page = int(m_wave->width() * m_wave->framesPerPixel());
        m_scroll->setRange(0, std::max(0, s->frames() - page));
        m_scroll->setPageStep(std::max(1, page));
        m_scroll->setSingleStep(std::max(1, page / 20));
        m_scroll->setValue(int(m_wave->firstFrame()));
    });
    connect(m_scroll, &QScrollBar::valueChanged, this, [this](int v) { m_wave->scrollTo(v); });
    connect(m_wave, &WaveView::selectionChanged, this, [this] { refresh(); });
    connect(m_wave, &WaveView::loopDragged, this, [this](bool sustain, int a, int b, bool) {
        const Sample *s = m_session->currentSample();
        if (s) setLoop(sustain, {sustain ? s->sustain.mode : s->loop.mode, a, b}, "loopdrag");
    });
    connect(m_wave, &WaveView::drawn, this, &SoundPage::drawStroke);
    connect(m_draw, &QToolButton::toggled, m_wave, &WaveView::setDrawing);

    const auto loopFrom = [](QComboBox *mode, QSpinBox *a, QSpinBox *b) { return Loop{LoopMode(mode->currentIndex()), a->value(), b->value()}; };
    const auto bindLoop = [&](bool sustain, QComboBox *mode, QSpinBox *a, QSpinBox *b) {
        const auto apply = [=] {
            Loop l = loopFrom(mode, a, b);
            const Sample *s = m_session->currentSample();
            if (!s) return;
            if (l.end <= l.start) { l.start = 0; l.end = s->frames(); }
            setLoop(sustain, l, sustain ? "sus" : "loop");
        };
        connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, apply);
        connect(a, QOverload<int>::of(&QSpinBox::valueChanged), this, apply);
        connect(b, QOverload<int>::of(&QSpinBox::valueChanged), this, apply);
    };
    bindLoop(false, m_loopMode, m_loopStart, m_loopEnd);
    bindLoop(true, m_susMode, m_susStart, m_susEnd);
    connect(m_rate, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) { edit("Tune", [v](Sample &s) { s.c5speed = v; }, "rate"); });
    connect(m_volume, &ValueSlider::edited, this, [this](int v) { edit("Note volume", [v](Sample &s) { s.volume = v; }, "volume"); });
    connect(m_global, &ValueSlider::edited, this, [this](int v) { edit("Overall level", [v](Sample &s) { s.globalVolume = v; }, "global"); });
    connect(m_usePan, &QCheckBox::toggled, this, [this](bool on) { edit("Sample position", [&](Sample &s) { s.panning = on ? m_pan->value() : -1; }); });
    connect(m_pan, &ValueSlider::edited, this, [this](int v) { edit("Sample position", [v](Sample &s) { s.panning = v; }, "pan"); });
    connect(m_vibDepth, &ValueSlider::edited, this, [this](int v) { edit("Vibrato", [v](Sample &s) { s.vibDepth = v; if (v && !s.vibSpeed) s.vibSpeed = 12; }, "vd"); });
    connect(m_vibSpeed, &ValueSlider::edited, this, [this](int v) { edit("Vibrato", [v](Sample &s) { s.vibSpeed = v; }, "vs"); });
    connect(m_vibRate, &ValueSlider::edited, this, [this](int v) { edit("Vibrato", [v](Sample &s) { s.vibRate = v; }, "vr"); });
    connect(m_vibWave, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int v) { edit("Vibrato", [v](Sample &s) { s.vibWave = v; }); });

    connect(session, &Session::songChanged, this, [this](unsigned c) { if (c & ChangedInstruments) refresh(); });
    connect(session, &Session::instrumentChanged, this, &SoundPage::refresh);
    connect(session, &Session::sampleChanged, this, &SoundPage::refresh);
    auto *keys = new PianoKeyFilter(session, this);
    keys->sample = [this] { return m_session->currentSample() ? m_session->sample() : -1; };
    refresh();
}

void SoundPage::refresh()
{
    const Instrument *ins = m_session->song().instrument(m_session->instrument());
    const Sample *s = m_session->currentSample();
    {
        const QSignalBlocker b(m_samples);
        QStringList names;
        if (ins)
            for (size_t i = 0; i < ins->samples.size(); ++i)
                names << QString("%1  %2").arg(i + 1).arg(ins->samples[i].name.isEmpty() ? "(no name)" : ins->samples[i].name);
        QStringList now;
        for (int i = 0; i < m_samples->count(); ++i) now << m_samples->itemText(i);
        if (now != names) { m_samples->clear(); m_samples->addItems(names); }
        m_samples->setCurrentIndex(s ? m_session->sample() : -1);
        m_samples->setEnabled(names.size() > 0);
    }
    const bool has = s && !s->isEmpty();
    m_wave->setVisible(has);
    m_scroll->setVisible(has);
    m_empty->setVisible(!has);
    m_settings->setEnabled(has);
    m_empty->setText(!ins ? "Choose or add an instrument in the list on the left to see its sound here."
                          : "This instrument has no sound yet.\n\nClick \"Load\" above, drop a sound file here, or choose More > New blank wave to draw your own.");
    const bool moved = m_shownInstrument != m_session->instrument() || m_shownSample != m_session->sample();
    m_shownInstrument = m_session->instrument();
    m_shownSample = m_session->sample();
    m_wave->setSample(s ? *s : Sample{});
    if (moved) { m_wave->select(0, 0); m_wave->showAll(); return; }   // select() refreshes again
    if (!has) { m_info->clear(); return; }
    const double seconds = double(s->frames()) / s->c5speed;
    QString info = QString("%1 s, %2").arg(seconds, 0, 'f', seconds < 1 ? 3 : 2).arg(s->data->channels == 2 ? "stereo" : "mono");
    if (m_wave->hasSelection())
        info = QString("Selected %1 s of %2").arg(double(m_wave->selEnd() - m_wave->selStart()) / s->c5speed, 0, 'f', 3).arg(info);
    m_info->setText(info);
    showValue(m_loopMode, int(s->loop.mode));
    showValue(m_loopStart, s->loop.start);
    showValue(m_loopEnd, s->loop.end);
    showValue(m_susMode, int(s->sustain.mode));
    showValue(m_susStart, s->sustain.start);
    showValue(m_susEnd, s->sustain.end);
    m_loopStart->setEnabled(s->loop.active());
    m_loopEnd->setEnabled(s->loop.active());
    m_susStart->setEnabled(s->sustain.active());
    m_susEnd->setEnabled(s->sustain.active());
    showValue(m_rate, s->c5speed);
    m_volume->setValue(s->volume);
    m_global->setValue(s->globalVolume);
    { const QSignalBlocker b(m_usePan); m_usePan->setChecked(s->panning >= 0); }
    m_pan->setEnabled(s->panning >= 0);
    m_pan->setValue(s->panning >= 0 ? s->panning : 32);
    m_vibDepth->setValue(s->vibDepth);
    m_vibSpeed->setValue(s->vibSpeed);
    m_vibRate->setValue(s->vibRate);
    showValue(m_vibWave, s->vibWave);
    emit m_wave->viewChanged();
}

void SoundPage::tick()
{
    m_wave->setPlayPositions(m_session->audio().with([&](Player &p) { return p.samplePosition(m_session->instrument(), m_session->sample()); }));
}

// =============================================================== editing ===

void SoundPage::edit(const QString &what, const std::function<void(Sample &)> &f, const QString &mergeKey)
{
    const Sample *now = m_session->currentSample();
    if (!now || now->isEmpty()) return;
    Sample next = *now;
    f(next);
    const int number = m_session->instrument(), index = m_session->sample();
    m_session->edit(what, ChangedInstruments, [&](Song &s) { s.editInstrument(number).samples[size_t(index)] = next; },
                    mergeKey.isEmpty() ? QString() : QString("sample.%1.%2.%3").arg(number).arg(index).arg(mergeKey));
}

bool SoundPage::range(int &from, int &to) const
{
    const Sample *s = m_session->currentSample();
    if (!s || s->isEmpty()) return false;
    from = m_wave->hasSelection() ? m_wave->selStart() : 0;
    to = m_wave->hasSelection() ? m_wave->selEnd() : s->frames();
    return to > from;
}

void SoundPage::process(const QString &what, const std::function<SampleDataPtr(const SampleData &, int, int)> &f)
{
    int a, b;
    if (range(a, b)) edit(what, [&](Sample &s) { s.data = f(*s.data, a, b); });
}

void SoundPage::setLoop(bool sustain, const Loop &loop, const QString &mergeKey)
{
    edit(sustain ? "Held loop" : "Loop", [&](Sample &s) {
        (sustain ? s.sustain : s.loop) = loop;
        s.clampLoops();
    }, mergeKey);
}

void SoundPage::drawStroke(const std::vector<QPoint> &stroke)
{
    if (stroke.size() < 2) return;
    QPoint a = stroke.front(), b = stroke.back();
    if (a.x() > b.x()) std::swap(a, b);
    edit("Draw", [&](Sample &s) {
        std::vector<int16_t> pcm = s.data->pcm;
        for (int x = a.x(); x <= b.x(); ++x) {
            const double t = b.x() == a.x() ? 1 : double(x - a.x()) / (b.x() - a.x());
            for (int c = 0; c < s.data->channels; ++c) pcm[size_t(x * s.data->channels + c)] = int16_t(a.y() + (b.y() - a.y()) * t);
        }
        s.data = SampleOps::make(std::move(pcm), s.data->channels);
    }, "draw");
}

void SoundPage::detectPitch()
{
    const Sample *s = m_session->currentSample();
    if (!s || s->isEmpty()) return;
    // A single drawn cycle is too short to analyse, so look at it repeated.
    SampleDataPtr data = s->data;
    if (s->loop.active() && s->loop.end - s->loop.start < 4096) {
        std::vector<int16_t> pcm;
        while (pcm.size() < size_t(16384 * data->channels))
            pcm.insert(pcm.end(), data->pcm.begin() + long(s->loop.start) * data->channels, data->pcm.begin() + long(s->loop.end) * data->channels);
        data = SampleOps::make(std::move(pcm), data->channels);
    }
    const double hz = SampleOps::detectPitch(*data, s->c5speed);
    if (hz <= 0) {
        emit message("No clear pitch was found. This works best with a single, steady note; drums and chords have no pitch to find.");
        return;
    }
    const double semis = 12 * std::log2(hz / kMiddleC);
    const double nearestC = 12 * std::round(semis / 12);
    const double correction = nearestC - semis;
    if (std::abs(correction) < 0.03) { emit message("This sound is already in tune."); return; }
    edit("Tune automatically", [&](Sample &smp) { smp.c5speed = int(std::lround(smp.c5speed * std::pow(2.0, correction / 12))); });
    emit message(QString("Heard %1 Hz and moved it %2 by %3 semitones. C now plays a real C.").arg(hz, 0, 'f', 1).arg(correction > 0 ? "up" : "down").arg(std::abs(correction), 0, 'f', 2));
}

void SoundPage::playSelection()
{
    const Sample *s = m_session->currentSample();
    if (!s || s->isEmpty()) return;
    auto ins = std::make_shared<Instrument>();
    Sample part = *s;
    int a, b;
    if (range(a, b) && m_wave->hasSelection()) {
        part.data = SampleOps::crop(*s->data, a, b);
        part.loop = part.sustain = Loop{};
    }
    ins->samples.push_back(part);
    ins->fadeOut = 256;
    // A looped sound would never end by itself, so let it go after a while.
    m_session->audio().with([&](Player &p) { p.setAudition(ins); p.previewOn(0x50000, Player::kAudition, kNoteMiddleC, 64, 0); if (part.loop.active()) p.previewOff(0x50000); });
}

// ============================================================= clipboard ===

void SoundPage::copy()
{
    int a, b;
    const Sample *s = m_session->currentSample();
    if (!range(a, b)) return;
    m_clip = SampleOps::crop(*s->data, a, b);
    emit message("Copied. Click where it should go and paste.");
}

void SoundPage::cut() { copy(); removeSelection(); }

void SoundPage::paste()
{
    if (!m_clip) { emit message("There is no sound to paste yet. Select a part and copy it first."); return; }
    const int at = m_wave->selStart(), length = m_clip->frames();
    int a = 0, b = 0;
    const bool replace = m_wave->hasSelection() && range(a, b);
    edit("Paste sound", [&](Sample &s) {
        SampleDataPtr base = replace ? SampleOps::remove(*s.data, a, b) : s.data;
        s.data = SampleOps::insert(*base, at, *m_clip);
        s.clampLoops();
    });
    m_wave->select(at, at + length);
}

void SoundPage::removeSelection()
{
    int a, b;
    if (!m_wave->hasSelection() || !range(a, b)) { emit message("Drag over the part you want to delete first."); return; }
    const Sample *s = m_session->currentSample();
    if (b - a >= s->frames()) { emit message("That is the whole sound. Use the X button at the top to remove the sample."); return; }
    edit("Delete part of the sound", [&](Sample &smp) {
        smp.data = SampleOps::remove(*smp.data, a, b);
        // Keep the loops on the same bit of sound where possible.
        for (Loop *l : {&smp.loop, &smp.sustain})
            for (int *p : {&l->start, &l->end}) *p = *p >= b ? *p - (b - a) : std::min(*p, a);
        smp.clampLoops();
    });
    m_wave->select(a, a);
}

void SoundPage::selectAll() { m_wave->select(0, 0x7FFFFFFF); }

// ================================================================= files ===

void SoundPage::loadSample(bool asNew)
{
    if (!m_session->instrument()) { emit message("Add an instrument first, using the button on the left."); return; }
    QSettings settings;
    const QStringList files = asNew ? QFileDialog::getOpenFileNames(this, "Add samples", settings.value("soundFolder").toString(), Files::soundFileFilter())
                                    : QStringList(QFileDialog::getOpenFileName(this, "Load a sound", settings.value("soundFolder").toString(), Files::soundFileFilter()));
    if (files.isEmpty() || files.first().isEmpty()) return;
    settings.setValue("soundFolder", QFileInfo(files.first()).path());
    addSampleFiles(files, asNew);
}

void SoundPage::addSampleFiles(const QStringList &paths, bool asNew)
{
    const int number = m_session->instrument();
    if (!number) return;
    for (const QString &path : paths) {
        Sample next;
        const QString error = Files::loadSample(path, next);
        if (!error.isEmpty()) { QMessageBox::warning(this, "Could not load the sound", QFileInfo(path).fileName() + "\n\n" + error); continue; }
        int index = m_session->sample();
        m_session->edit("Load sound", ChangedInstruments, [&](Song &s) {
            Instrument &ins = s.editInstrument(number);
            if (asNew || index >= int(ins.samples.size())) {
                if (int(ins.samples.size()) >= kMaxSamplesPerInstrument) return;
                ins.samples.push_back(next);
                index = int(ins.samples.size()) - 1;
            } else {
                ins.samples[size_t(index)] = next;
            }
            if (ins.name.isEmpty() || ins.name == "New instrument") ins.name = next.name;
        });
        m_session->setSample(index);
    }
}

void SoundPage::saveWav()
{
    const Sample *s = m_session->currentSample();
    if (!s || s->isEmpty()) return;
    QSettings settings;
    QString path = QFileDialog::getSaveFileName(this, "Save the sample", settings.value("soundFolder").toString() + "/" + (s->name.isEmpty() ? QString("sample") : s->name) + ".wav", "WAV sound (*.wav)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".wav", Qt::CaseInsensitive)) path += ".wav";
    const QString error = Files::writeFile(path, Files::sampleToWav(*s));
    if (!error.isEmpty()) QMessageBox::warning(this, "Could not save", error);
    else emit message("Saved " + QFileInfo(path).fileName() + ".");
}

void SoundPage::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls() && m_session->instrument()) e->acceptProposedAction(); }

void SoundPage::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile()) files << u.toLocalFile();
    e->acceptProposedAction();
    if (!files.isEmpty()) addSampleFiles(files, files.size() > 1);
}
