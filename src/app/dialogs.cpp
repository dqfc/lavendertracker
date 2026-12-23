#include "dialogs.h"

#include "../io/demo_songs.h"
#include "../io/files.h"
#include "commands.h"
#include "help.h"
#include "piano_keys.h"
#include "session.h"
#include "theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <atomic>
#include <future>

static QLabel *wrapped(const QString &text, QWidget *parent, bool dim = false)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setProperty("dim", dim);
    return l;
}

// ================================================================= finder ===

FinderDialog::FinderDialog(std::vector<Entry> entries, QWidget *parent) : QDialog(parent), m_entries(std::move(entries))
{
    setWindowTitle("Find anything");
    resize(600, 460);
    auto *box = new QVBoxLayout(this);
    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText("What do you want to do? Try \"louder\", \"echo\", \"new pattern\"...");
    m_edit->setClearButtonEnabled(true);
    m_edit->installEventFilter(this);
    m_list = new QListWidget(this);
    m_detail = wrapped({}, this, true);
    m_detail->setMinimumHeight(m_detail->fontMetrics().height() * 2 + 4);
    box->addWidget(m_edit);
    box->addWidget(m_list, 1);
    box->addWidget(m_detail);
    Help::describe(m_edit, "Find anything", "Type a few letters. Commands run when you press Enter; effects and manual pages open.");
    Help::describe(m_list, "Results", "Use the arrow keys and Enter, or double-click.");
    connect(m_edit, &QLineEdit::textChanged, this, &FinderDialog::search);
    connect(m_edit, &QLineEdit::returnPressed, this, &FinderDialog::choose);
    connect(m_list, &QListWidget::itemActivated, this, &FinderDialog::choose);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        m_detail->setText(row >= 0 ? m_entries[size_t(m_shown[size_t(row)])].detail : QString());
    });
    search({});
}

void FinderDialog::search(const QString &text)
{
    const QStringList words = text.simplified().split(' ', Qt::SkipEmptyParts);
    std::vector<std::pair<int, int>> hits;     // score, index
    for (int i = 0; i < int(m_entries.size()); ++i) {
        const Entry &e = m_entries[size_t(i)];
        int score = 0;
        for (const QString &w : words) {
            if (e.title.startsWith(w, Qt::CaseInsensitive)) score += 0;
            else if (e.title.contains(" " + w, Qt::CaseInsensitive)) score += 1;
            else if (e.title.contains(w, Qt::CaseInsensitive)) score += 2;
            else if (e.detail.contains(w, Qt::CaseInsensitive)) score += 5;
            else { score = -1; break; }
        }
        if (score >= 0) hits.push_back({score, i});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    m_list->clear();
    m_shown.clear();
    for (const auto &h : hits) {
        if (m_shown.size() >= 200) break;
        const Entry &e = m_entries[size_t(h.second)];
        m_shown.push_back(h.second);
        m_list->addItem(e.kind + ":  " + e.title + (e.keys.isEmpty() ? QString() : "   [" + e.keys + "]"));
    }
    if (m_list->count()) m_list->setCurrentRow(0);
    else m_detail->setText("Nothing found. Try another word, or look in the manual (F1).");
}

void FinderDialog::choose()
{
    const int row = m_list->currentRow();
    if (row < 0) return;
    const auto run = m_entries[size_t(m_shown[size_t(row)])].run;
    accept();
    run();
}

bool FinderDialog::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        if (key == Qt::Key_Down || key == Qt::Key_Up || key == Qt::Key_PageDown || key == Qt::Key_PageUp) {
            QCoreApplication::sendEvent(m_list, e);
            return true;
        }
    }
    return QDialog::eventFilter(o, e);
}

// ============================================================== shortcuts ===

ShortcutsDialog::ShortcutsDialog(Commands *commands, QWidget *parent) : QDialog(parent), m_commands(commands)
{
    setWindowTitle("Change keyboard shortcuts");
    resize(720, 620);
    auto *box = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    m_preset = new QComboBox(this);
    m_preset->addItems({"Lavender (recommended)", "Classic tracker (like Impulse Tracker)"});
    m_preset->setCurrentIndex(commands->isClassic() ? 1 : 0);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText("Filter by name or key");
    m_filter->setClearButtonEnabled(true);
    top->addWidget(new QLabel("Set of keys:", this));
    top->addWidget(m_preset);
    top->addSpacing(12);
    top->addWidget(m_filter, 1);
    box->addLayout(top);
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels({"What it does", "Keys", "Works"});
    m_tree->setColumnWidth(0, 310);
    m_tree->setColumnWidth(1, 200);
    box->addWidget(m_tree, 1);
    m_about = wrapped({}, this);
    box->addWidget(m_about);
    auto *row = new QHBoxLayout;
    m_edit = new QKeySequenceEdit(this);
    m_set = new QPushButton("Use this key", this);
    m_add = new QPushButton("Add as second key", this);
    m_clear = new QPushButton("No key", this);
    m_reset = new QPushButton("Reset", this);
    row->addWidget(new QLabel("New key:", this));
    row->addWidget(m_edit, 1);
    for (QPushButton *b : {m_set, m_add, m_clear, m_reset}) { b->setAutoDefault(false); row->addWidget(b); }
    box->addLayout(row);
    m_warning = wrapped({}, this);
    box->addWidget(m_warning);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    box->addWidget(buttons);

    Help::describe(m_preset, "Set of keys", "The Lavender set follows the habits of ordinary programs. The classic set is closer to Impulse Tracker and Schism Tracker. Changing the set replaces your own changes.", {}, "shortcuts");
    Help::describe(m_filter, "Filter", "Shows only matching commands. You can also type a key such as \"Ctrl+D\" to see what it does.", {}, "shortcuts");
    Help::describe(m_tree, "All commands", "Everything the program can do, with its shortcuts.", {}, "shortcuts");
    Help::describe(m_edit, "New key", "Click here and press the new key or combination.", {}, "shortcuts");
    Help::describe(m_set, "Use this key", "Replaces the command's shortcuts with the new one.", {}, "shortcuts");
    Help::describe(m_add, "Add as second key", "Keeps the existing shortcuts and adds this one.", {}, "shortcuts");
    Help::describe(m_clear, "No key", "Removes all shortcuts from this command. It stays available in the menus.", {}, "shortcuts");
    Help::describe(m_reset, "Reset", "Goes back to the original shortcut of this command.", {}, "shortcuts");

    connect(m_preset, QOverload<int>::of(&QComboBox::activated), this, [this](int i) { m_commands->usePreset(i == 1); fill(); });
    connect(m_filter, &QLineEdit::textChanged, this, &ShortcutsDialog::fill);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &ShortcutsDialog::showCurrent);
    connect(m_edit, &QKeySequenceEdit::keySequenceChanged, this, [this](const QKeySequence &k) {
        // Only single key presses are used, not sequences of several.
        if (k.count() > 1) { const QSignalBlocker b(m_edit); m_edit->setKeySequence(QKeySequence(k[0])); }
        const QStringList others = m_commands->conflicts(currentId(), m_edit->keySequence());
        QStringList names;
        for (const QString &id : others) names << "\"" + m_commands->find(id)->name + "\"";
        m_warning->setText(names.isEmpty() ? QString() : span(Theme::current().warn, QString("This key is already used for %1. If you use it here, it will be taken away from there.").arg(names.join(" and ").toHtmlEscaped())));
    });
    connect(m_set, &QPushButton::clicked, this, [this] { apply(false); });
    connect(m_add, &QPushButton::clicked, this, [this] { apply(true); });
    connect(m_clear, &QPushButton::clicked, this, [this] { if (!currentId().isEmpty()) { m_commands->setKeys(currentId(), {}); fill(); } });
    connect(m_reset, &QPushButton::clicked, this, [this] { if (!currentId().isEmpty()) { m_commands->resetKey(currentId()); fill(); } });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    fill();
}

QString ShortcutsDialog::currentId() const
{
    return m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toString() : QString();
}

void ShortcutsDialog::fill()
{
    const QString keep = currentId(), f = m_filter->text();
    m_tree->clear();
    QMap<QString, QTreeWidgetItem *> groups;
    for (const QString &id : m_commands->ids()) {
        const Command *c = m_commands->find(id);
        const QString keys = m_commands->keyText(id, true);
        if (!f.isEmpty() && !c->name.contains(f, Qt::CaseInsensitive) && !c->help.contains(f, Qt::CaseInsensitive) && !keys.contains(f, Qt::CaseInsensitive)) continue;
        QTreeWidgetItem *&g = groups[c->category];
        if (!g) {
            g = new QTreeWidgetItem(m_tree, {c->category});
            g->setFlags(Qt::ItemIsEnabled);
            g->setExpanded(true);
        }
        auto *it = new QTreeWidgetItem(g, {c->name, keys, Commands::scopeText(c->scope)});
        it->setData(0, Qt::UserRole, id);
        it->setToolTip(0, c->help);
        if (id == keep) m_tree->setCurrentItem(it);
    }
    showCurrent();
}

void ShortcutsDialog::showCurrent()
{
    const QString id = currentId();
    const Command *c = m_commands->find(id);
    for (QWidget *w : std::initializer_list<QWidget *>{m_edit, m_set, m_add, m_clear, m_reset}) w->setEnabled(c);
    m_edit->clear();
    m_warning->clear();
    m_about->setText(c ? QString("<b>%1</b>. %2").arg(c->name.toHtmlEscaped(), c->help.toHtmlEscaped()) : QString("Choose a command above to change its key."));
}

void ShortcutsDialog::apply(bool addTo)
{
    const QString id = currentId();
    const QKeySequence key = m_edit->keySequence();
    if (id.isEmpty() || key.isEmpty()) return;
    for (const QString &other : m_commands->conflicts(id, key)) {
        QList<QKeySequence> left = m_commands->find(other)->keys;
        left.removeAll(key);
        m_commands->setKeys(other, left);
    }
    QList<QKeySequence> keys = addTo ? m_commands->find(id)->keys : QList<QKeySequence>();
    if (!keys.contains(key)) keys << key;
    m_commands->setKeys(id, keys);
    fill();
}

// ============================================================ preferences ===

bool openAudioFromSettings(Session *session)
{
    QSettings s;
    const int quality = s.value("quality", 2).toInt();
    session->audio().with([&](Player &p) { p.setInterpolation(Interpolation(std::clamp(quality, 0, 2))); });
    return session->audio().open(s.value("audioDevice").toString(), s.value("audioBuffer", 1024).toInt());
}

PreferencesDialog::PreferencesDialog(Session *session, QWidget *parent) : QDialog(parent), m_session(session)
{
    setWindowTitle("Preferences");
    setMinimumWidth(480);
    QSettings s;
    auto *form = new QFormLayout(this);
    form->setVerticalSpacing(9);
    m_theme = new QComboBox(this);
    m_theme->addItems({"Dark (lavender night)", "Light (lavender day)"});
    m_theme->setCurrentIndex(Theme::isDark() ? 0 : 1);
    m_device = new QComboBox(this);
    m_device->addItem("Computer's default", QString());
    for (const QString &d : AudioEngine::deviceNames()) m_device->addItem(d, d);
    m_device->setCurrentIndex(std::max(0, m_device->findData(s.value("audioDevice").toString())));
    m_device->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_buffer = new QComboBox(this);
    for (int n : {256, 512, 1024, 2048, 4096}) m_buffer->addItem(QString("%1 (%2 ms)").arg(n).arg(n * 1000 / 48000), n);
    m_buffer->setCurrentIndex(std::max(0, m_buffer->findData(s.value("audioBuffer", 1024).toInt())));
    m_quality = new QComboBox(this);
    m_quality->addItems({"Raw (crunchy, like old computers)", "Simple", "Smooth (recommended)"});
    m_quality->setCurrentIndex(s.value("quality", 2).toInt());
    m_layout = new QComboBox(this);
    m_layout->addItems(PianoKeys::layouts());
    m_layout->setCurrentText(PianoKeys::layout());
    m_audioState = wrapped({}, this, true);
    m_autosave = new QCheckBox("Keep a safety copy while I work", this);
    m_autosave->setChecked(s.value("autosave", true).toBool());
    m_welcome = new QCheckBox("Show the welcome window at the start", this);
    m_welcome->setChecked(s.value("showWelcome", true).toBool());
    form->addRow("Colours", m_theme);
    form->addRow("Sound output", m_device);
    form->addRow("Sound buffer", m_buffer);
    form->addRow("Sound quality", m_quality);
    form->addRow(QString(), m_audioState);
    form->addRow("Keyboard labels", m_layout);
    form->addRow(m_autosave);
    form->addRow(m_welcome);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    form->addRow(buttons);
    Help::describe(m_theme, "Colours", "Dark is easy on the eyes at night, light is easier to read in a bright room.");
    Help::describe(m_device, "Sound output", "Which speakers or headphones to use.", {}, "trouble");
    Help::describe(m_buffer, "Sound buffer", "Small values make notes respond faster when you press a key. If the sound crackles, choose a larger one.", {}, "trouble");
    Help::describe(m_quality, "Sound quality", "How samples are smoothed when played at other pitches. \"Raw\" gives an old-school, gritty sound. Exported files always use \"Smooth\".");
    Help::describe(m_layout, "Keyboard labels", "What is printed on your keyboard. This only changes the letters shown on the on-screen piano; the keys themselves work by position.", {}, "patterns");
    Help::describe(m_autosave, "Safety copy", "Saves a hidden copy of unsaved work every minute. If the program or the computer crashes, it is offered to you next time.", {}, "files");
    Help::describe(m_welcome, "Welcome window", "The window with suggestions for getting started.");
    connect(m_theme, QOverload<int>::of(&QComboBox::activated), this, [this](int i) { QSettings().setValue("darkTheme", i == 0); emit themeChanged(); });
    for (QComboBox *c : {m_device, m_buffer, m_quality}) connect(c, QOverload<int>::of(&QComboBox::activated), this, &PreferencesDialog::applyAudio);
    connect(m_layout, QOverload<int>::of(&QComboBox::activated), this, [this] { PianoKeys::setLayout(m_layout->currentText()); emit m_session->settingsChanged(); });
    connect(m_autosave, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("autosave", on); });
    connect(m_welcome, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("showWelcome", on); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (!m_session->audio().isOpen()) m_audioState->setText("No sound output is working at the moment: " + m_session->audio().lastError());
}

void PreferencesDialog::applyAudio()
{
    QSettings s;
    s.setValue("audioDevice", m_device->currentData());
    s.setValue("audioBuffer", m_buffer->currentData());
    s.setValue("quality", m_quality->currentIndex());
    m_audioState->setText(openAudioFromSettings(m_session) ? "The sound output is working." : "This sound output could not be opened: " + m_session->audio().lastError());
}

// ================================================================= export ===

ExportDialog::ExportDialog(Session *session, QWidget *parent) : QDialog(parent), m_session(session)
{
    setWindowTitle("Export as a sound file");
    setMinimumWidth(440);
    auto *form = new QFormLayout(this);
    form->setVerticalSpacing(9);
    form->addRow(wrapped("Turns your finished song into a WAV file that any music player, phone or video editor can play.", this));
    m_quality = new QComboBox(this);
    m_quality->addItem("CD quality (44.1 kHz, 16 bit)", QPoint(44100, 16));
    m_quality->addItem("High quality (48 kHz, 24 bit)", QPoint(48000, 24));
    m_quality->addItem("For further editing (48 kHz, 32 bit float)", QPoint(48000, 32));
    m_quality->setCurrentIndex(1);
    m_normalize = new QCheckBox("Make it as loud as possible", this);
    m_normalize->setChecked(true);
    m_separate = new QCheckBox("One file for each channel", this);
    m_fade = new QDoubleSpinBox(this);
    m_fade->setRange(0, 60);
    m_fade->setDecimals(0);
    m_fade->setSuffix(" s");
    const Player::Length len = Player::measure(session->songPtr());
    m_fade->setValue(len.loops ? 8 : 0);
    m_fade->setEnabled(len.loops);
    form->addRow("Quality", m_quality);
    form->addRow(m_normalize);
    form->addRow(m_separate);
    form->addRow("Fade out at the end", m_fade);
    form->addRow(wrapped(QString("The song is %1:%2 long%3").arg(int(len.seconds) / 60).arg(int(len.seconds) % 60, 2, 10, QChar('0'))
                             .arg(len.loops ? " and then jumps back to repeat for ever. The file will play it once and then fade out." : "."), this, true));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    buttons->addButton("Export...", QDialogButtonBox::AcceptRole)->setDefault(true);
    form->addRow(buttons);
    Help::describe(m_quality, "Quality", "CD quality is fine for listening. The others take more space but survive further editing better.", {}, "files");
    Help::describe(m_normalize, "As loud as possible", "Raises the whole song evenly until its loudest moment just fits.", {}, "files");
    Help::describe(m_separate, "One file per channel", "Useful for mixing the song in another program. Such files are also called stems.", {}, "files");
    Help::describe(m_fade, "Fade out", "Only for songs that repeat for ever: how long it takes to fade away after the first time through.", {}, "files");
    connect(buttons, &QDialogButtonBox::accepted, this, &ExportDialog::run);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void ExportDialog::run()
{
    QSettings settings;
    const QString name = m_session->path().isEmpty() ? (m_session->song().title.isEmpty() ? QString("song") : m_session->song().title) : QFileInfo(m_session->path()).completeBaseName();
    QString path = QFileDialog::getSaveFileName(this, "Export as a sound file", settings.value("exportFolder").toString() + "/" + name + ".wav", "WAV sound (*.wav)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".wav", Qt::CaseInsensitive)) path += ".wav";
    settings.setValue("exportFolder", QFileInfo(path).path());
    Files::ExportOptions o;
    o.sampleRate = m_quality->currentData().toPoint().x();
    o.bits = m_quality->currentData().toPoint().y();
    o.normalize = m_normalize->isChecked();
    o.separateChannels = m_separate->isChecked();
    o.fadeOutSeconds = m_fade->value();
    m_session->stop();

    // The work happens on another thread, so that the window stays alive.
    std::atomic<double> progress{0};
    std::atomic<bool> cancelled{false};
    QStringList written;
    const SongPtr song = m_session->songPtr();
    auto job = std::async(std::launch::async, [&] {
        return Files::exportWav(song, path, o, [&](double p) { progress = p; return !cancelled; }, &written);
    });
    QProgressDialog bar("Exporting...", "Cancel", 0, 1000, this);
    bar.setWindowModality(Qt::WindowModal);
    bar.setMinimumDuration(300);
    while (job.wait_for(std::chrono::milliseconds(30)) != std::future_status::ready) {
        bar.setValue(int(progress * 999));
        QCoreApplication::processEvents();
        if (bar.wasCanceled()) cancelled = true;
    }
    const QString error = job.get();
    bar.reset();
    if (cancelled) return;
    if (!error.isEmpty()) { QMessageBox::warning(this, "Could not export", error); return; }
    QMessageBox::information(this, "Finished", written.size() == 1 ? "Your song was saved as\n" + written.first() : QString("%1 files were written to\n%2").arg(written.size()).arg(QFileInfo(path).path()));
    accept();
}

// =================================================================== echo ===

EchoDialog::EchoDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Add an echo");
    auto *form = new QFormLayout(this);
    form->addRow(wrapped("Copies the notes of this channel into the channel to the right, a little later and quieter. If some rows are selected, only those are copied.", this));
    m_rows = new QSpinBox(this);
    m_rows->setRange(1, 32);
    m_rows->setValue(3);
    m_percent = new QSpinBox(this);
    m_percent->setRange(5, 100);
    m_percent->setValue(35);
    m_percent->setSuffix("%");
    form->addRow("Rows later", m_rows);
    form->addRow("Volume", m_percent);
    Help::describe(m_rows, "Rows later", "3 gives a lively, bouncing echo; 4 lands exactly on the next beat.", {}, "recipes");
    Help::describe(m_percent, "Volume of the echo", "Compared to the original notes. 30 to 40% sounds natural.", {}, "recipes");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText("Add echo");
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    form->addRow(buttons);
}

int EchoDialog::rows() const { return m_rows->value(); }
int EchoDialog::percent() const { return m_percent->value(); }

// ============================================================= demo songs ===

DemoSongsDialog::DemoSongsDialog(Session *session, QWidget *parent) : QDialog(parent), m_session(session)
{
    setWindowTitle("Demo songs");
    // Tall enough for the whole list, where the screen allows it.
    resize(640, std::min(730, screen()->availableGeometry().height() * 4 / 5));
    auto *box = new QVBoxLayout(this);
    box->addWidget(wrapped("Finished songs to listen to and take apart. Double-click one to open it.", this));
    m_list = new QTreeWidget(this);
    m_list->setHeaderLabels({"Song", "By", "Channels", "Length"});
    m_list->setRootIsDecorated(false);
    m_list->setAllColumnsShowFocus(true);
    m_list->setUniformRowHeights(true);
    for (const DemoSong &d : demoSongs()) {
        auto *it = new QTreeWidgetItem(m_list, {d.title, d.composer, QString::number(d.channels), QString("%1:%2").arg(d.seconds / 60).arg(d.seconds % 60, 2, 10, QChar('0'))});
        it->setSizeHint(0, {0, fontMetrics().height() + 8});
        for (int column : {2, 3}) it->setTextAlignment(column, int(Qt::AlignRight | Qt::AlignVCenter));
        for (int column : {1, 2, 3}) it->setForeground(column, Theme::current().dim);
    }
    for (int column : {2, 3}) m_list->headerItem()->setTextAlignment(column, int(Qt::AlignRight | Qt::AlignVCenter));
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionsClickable(false);
    box->addWidget(m_list, 1);
    m_about = wrapped({}, this);
    m_about->setMinimumHeight(m_about->fontMetrics().height() * 4);
    m_about->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    box->addWidget(m_about);
    auto *buttons = new QDialogButtonBox(this);
    m_listen = buttons->addButton("Listen", QDialogButtonBox::ActionRole);
    m_listen->setCheckable(true);
    m_listen->setAutoDefault(false);
    auto *open = buttons->addButton("Open this song", QDialogButtonBox::AcceptRole);
    open->setIcon(makeIcon("open"));
    open->setDefault(true);
    buttons->addButton(QDialogButtonBox::Cancel);
    box->addWidget(buttons);
    Help::describe(m_list, "Demo songs", "Finished songs that come with the program. Press Space to listen to the selected one, and Enter to open it.", {}, "files");
    Help::describe(m_listen, "Listen", "Plays the selected song. The song you are working on stays open.", {}, "files");
    Help::describe(open, "Open this song", "Opens the song, so that you can look inside and change it. You are asked first if there is anything unsaved.", {}, "files");

    m_watch = new QTimer(this);
    m_watch->setInterval(150);
    connect(m_watch, &QTimer::timeout, this, [this] { if (!m_session->isPlayingExample()) listen(false); });
    connect(m_listen, &QPushButton::clicked, this, &DemoSongsDialog::listen);
    auto *space = new QShortcut(QKeySequence(Qt::Key_Space), m_list);
    space->setContext(Qt::WidgetShortcut);
    connect(space, &QShortcut::activated, m_listen, &QPushButton::click);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &DemoSongsDialog::select);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    listen(false);
    m_list->setCurrentItem(m_list->topLevelItem(0));
    m_list->setFocus();
}

const DemoSong &DemoSongsDialog::chosen() const { return demoSongs()[size_t(std::max(0, m_list->indexOfTopLevelItem(m_list->currentItem())))]; }

void DemoSongsDialog::select()
{
    const DemoSong &d = chosen();
    const QString terms = d.terms();
    m_about->setText(QString(d.about).toHtmlEscaped() + (terms.isEmpty() ? QString() : "<br>" + span(Theme::current().dim, terms)));
    if (m_listen->isChecked()) listen(true);   // go on with the new one
}

void DemoSongsDialog::listen(bool on)
{
    if (on) m_session->playExample(std::make_shared<Song>(loadDemoSong(chosen())), true);
    else m_session->endExample();
    on ? m_watch->start() : m_watch->stop();
    m_listen->setChecked(on);
    m_listen->setText(on ? "Stop" : "Listen");
    m_listen->setIcon(makeIcon(on ? "stop" : "play-song"));
}

void DemoSongsDialog::done(int r)
{
    listen(false);
    QDialog::done(r);
}

// ================================================================ welcome ===

WelcomeDialog::WelcomeDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Welcome to Lavender Tracker");
    setMinimumWidth(500);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(24, 20, 24, 18);
    box->setSpacing(10);
    auto *head = new QHBoxLayout;
    auto *icon = new QLabel(this);
    icon->setPixmap(appIcon().pixmap(64, 64));
    auto *title = new QLabel("<span style=\"font-size:20px;font-weight:bold;\">Welcome to Lavender Tracker</span><br>Make music by filling in a grid, one note at a time.", this);
    title->setWordWrap(true);
    head->addWidget(icon);
    head->addWidget(title, 1);
    box->addLayout(head);
    box->addSpacing(6);
    const auto option = [&](const QString &name, const QString &text, Choice c, bool primary) {
        auto *b = new QPushButton(this);
        b->setMinimumHeight(56);
        auto *in = new QVBoxLayout(b);
        in->setContentsMargins(14, 6, 14, 6);
        in->setSpacing(1);
        auto *n = new QLabel("<b>" + name + "</b>", b);
        auto *t = new QLabel(text, b);
        t->setProperty("dim", true);
        for (QLabel *l : {n, t}) { l->setAttribute(Qt::WA_TransparentForMouseEvents); in->addWidget(l); }
        b->setMinimumWidth(in->sizeHint().width());
        b->setAccessibleName(name);
        b->setAccessibleDescription(text);
        b->setDefault(primary);
        b->setAutoDefault(primary);
        connect(b, &QPushButton::clicked, this, [this, c] { m_choice = c; accept(); });
        box->addWidget(b);
    };
    option("Take the guided tour", "Build your first beat in about five minutes. Best if trackers are new to you.", Tour, true);
    option("Open a demo song", "Listen to finished songs and look at how they were made.", Demo, false);
    option("Start with an empty song", "Jump straight in.", Empty, false);
    option("I already know trackers", "Empty song with keys similar to Impulse Tracker and Schism Tracker.", Classic, false);
    auto *again = new QCheckBox("Show this window at the start", this);
    again->setChecked(QSettings().value("showWelcome", true).toBool());
    connect(again, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("showWelcome", on); });
    box->addSpacing(4);
    box->addWidget(again);
}
