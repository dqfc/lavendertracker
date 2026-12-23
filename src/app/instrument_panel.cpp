#include "instrument_panel.h"

#include "../core/starter_sounds.h"
#include "../io/files.h"
#include "controls.h"
#include "help.h"
#include "session.h"
#include "theme.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

InstrumentPanel::InstrumentPanel(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    setAcceptDrops(true);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(8, 8, 8, 8);
    box->setSpacing(6);

    m_add = new QToolButton(this);
    m_add->setText("Add a sound");
    m_add->setIcon(makeIcon("add"));
    m_add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_add->setPopupMode(QToolButton::InstantPopup);
    m_add->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto *menu = new QMenu(m_add);
    menu->setToolTipsVisible(true);
    const auto item = [&](const QString &text, const QString &tip, void (InstrumentPanel::*slot)()) {
        QAction *a = menu->addAction(text, this, slot);
        a->setToolTip(tip);
    };
    item("From the sound library...", "Drums, basses, keys, real instruments and more that come with the program. The easiest way to start.", &InstrumentPanel::openLibrary);
    item("From a sound file...", "Load your own recording: WAV, MP3, FLAC, OGG...", &InstrumentPanel::loadFiles);
    item("From another song...", "Borrow instruments from a tracker song (.it, .xm, .s3m, .mod or .lavender).", &InstrumentPanel::importFromSong);
    menu->addSeparator();
    item("Empty instrument", "A blank one, to draw a wave or load samples into by hand.", &InstrumentPanel::addEmpty);
    m_add->setMenu(menu);

    m_list = new QListWidget(this);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_empty = new QLabel("No sounds yet.\n\nClick \"Add a sound\", or drop sound files here.", m_list);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setProperty("dim", true);
    m_empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *overlay = new QVBoxLayout(m_list);
    overlay->addWidget(m_empty);

    m_copy = new QToolButton(this);
    m_copy->setIcon(makeIcon("duplicate"));
    m_remove = new QToolButton(this);
    m_remove->setIcon(makeIcon("remove"));
    for (QToolButton *b : {m_add, m_copy, m_remove}) b->setFocusPolicy(Qt::NoFocus);
    auto *top = new QHBoxLayout;
    top->setSpacing(4);
    top->addWidget(m_add, 1);
    top->addWidget(m_copy);
    top->addWidget(m_remove);
    box->addLayout(top);
    box->addWidget(m_list, 1);

    Help::describe(m_add, "Add a sound", "A song needs instruments before it can make any sound. Pick one from the built-in library, load your own recording, or borrow one from another song.", {}, "instruments");
    Help::describe(m_list, "Instruments", "The sounds of this song. The selected one is used for the notes you type. Its number appears next to each note in the pattern. Double-click to look at its sound, right-click for more.", {}, "instruments");
    Help::describe(m_copy, "Copy instrument", "Makes a second, separate instrument with the same sound, so that you can change one and keep the other.", {}, "instruments");
    Help::describe(m_remove, "Remove instrument", "Takes this instrument out of the song, together with the notes that use it. Undo brings everything back.", {}, "instruments");

    connect(m_copy, &QToolButton::clicked, this, &InstrumentPanel::duplicate);
    connect(m_remove, &QToolButton::clicked, this, &InstrumentPanel::remove);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) { if (!m_updating && row >= 0) m_session->setInstrument(row + 1); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &InstrumentPanel::openSoundPage);
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QMenu m(this);
        if (m_list->itemAt(p)) {
            m.addAction("Rename...", this, &InstrumentPanel::rename);
            m.addAction("Make a copy", this, &InstrumentPanel::duplicate);
            m.addAction("Remove", this, &InstrumentPanel::remove);
            m.addSeparator();
        }
        for (QAction *a : m_add->menu()->actions()) m.addAction(a);
        m.exec(m_list->mapToGlobal(p));
    });
    connect(session, &Session::songChanged, this, [this](unsigned c) { if (c & ChangedInstruments) rebuild(); });
    connect(session, &Session::instrumentChanged, this, &InstrumentPanel::rebuild);
    m_list->setFocusPolicy(Qt::NoFocus);       // the keys keep going to the page next to it
    rebuild();
}

void InstrumentPanel::rebuild()
{
    m_updating = true;
    const Song &song = m_session->song();
    const int n = int(song.instruments.size());
    while (m_list->count() > n) delete m_list->takeItem(m_list->count() - 1);
    while (m_list->count() < n) m_list->addItem(new QListWidgetItem);
    for (int i = 0; i < n; ++i) {
        const Instrument &ins = *song.instruments[size_t(i)];
        QListWidgetItem *it = m_list->item(i);
        const QString text = QString("%1  %2").arg(i + 1, 2, 10, QChar('0')).arg(ins.name.isEmpty() ? "(no name)" : ins.name);
        if (it->text() != text) it->setText(text);
        it->setForeground(ins.hasSound() ? QBrush() : QBrush(Theme::current().dim));
        it->setToolTip(!ins.hasSound() ? QString("This instrument has no sound yet.")
                       : ins.samples.size() > 1 ? QString("%1 sounds, spread over the keyboard.").arg(ins.samples.size()) : QString());
    }
    m_list->setCurrentRow(m_session->instrument() - 1);
    m_empty->setVisible(n == 0);
    m_copy->setEnabled(n > 0);
    m_remove->setEnabled(n > 0);
    m_updating = false;
}

void InstrumentPanel::addInstrument(const Instrument &ins)
{
    if (int(m_session->song().instruments.size()) >= kMaxInstruments) {
        emit message(QString("The song is full: it can hold %1 instruments.").arg(kMaxInstruments));
        return;
    }
    m_session->edit("Add " + (ins.name.isEmpty() ? QString("instrument") : ins.name), ChangedInstruments, [&](Song &s) { s.addInstrument(ins); });
    m_session->setInstrument(int(m_session->song().instruments.size()));
    emit message(QString("Added \"%1\" as instrument %2.").arg(ins.name).arg(m_session->instrument()));
}

void InstrumentPanel::openLibrary()
{
    SoundLibraryDialog d(m_session, this);
    connect(&d, &SoundLibraryDialog::chosen, this, &InstrumentPanel::addInstrument);
    d.exec();
}

void InstrumentPanel::addEmpty()
{
    Instrument ins;
    ins.name = "New instrument";
    ins.fadeOut = 64;
    addInstrument(ins);
    emit openSoundPage();
}

void InstrumentPanel::loadFiles()
{
    QSettings settings;
    const QStringList files = QFileDialog::getOpenFileNames(this, "Add sound files", settings.value("soundFolder").toString(), Files::soundFileFilter());
    if (files.isEmpty()) return;
    settings.setValue("soundFolder", QFileInfo(files.first()).path());
    addFiles(files);
}

void InstrumentPanel::addFiles(const QStringList &paths)
{
    QStringList problems;
    for (const QString &path : paths) {
        Sample s;
        const QString error = Files::loadSample(path, s);
        if (!error.isEmpty()) { problems << QFileInfo(path).fileName() + ": " + error; continue; }
        Instrument ins;
        ins.name = s.name;
        ins.fadeOut = 64;                      // a short, natural release
        ins.samples.push_back(s);
        addInstrument(ins);
    }
    if (!problems.isEmpty()) QMessageBox::warning(this, "Some files could not be loaded", problems.join("\n\n"));
}

void InstrumentPanel::importFromSong()
{
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName(this, "Borrow instruments from a song", settings.value("songFolder").toString(),
                                                      "Songs (*.lavender *.it *.xm *.s3m *.mod);;All files (*)");
    if (path.isEmpty()) return;
    const LoadResult r = Files::loadSong(path);
    if (!r.song) { QMessageBox::warning(this, "Could not open the song", r.error); return; }

    QDialog d(this);
    d.setWindowTitle("Borrow instruments");
    d.resize(380, 460);
    auto *box = new QVBoxLayout(&d);
    box->addWidget(new QLabel("Tick the instruments to copy into your song.\nSelect one and use the piano keys to hear it."));
    auto *list = new QListWidget(&d);
    std::vector<int> numbers;
    for (int i = 0; i < int(r.song->instruments.size()); ++i) {
        const Instrument &ins = *r.song->instruments[size_t(i)];
        if (!ins.hasSound()) continue;
        auto *it = new QListWidgetItem(QString("%1  %2").arg(i + 1, 2, 10, QChar('0')).arg(ins.name.isEmpty() ? "(no name)" : ins.name), list);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Unchecked);
        numbers.push_back(i);
    }
    connect(list, &QListWidget::currentRowChanged, &d, [&](int row) {
        if (row < 0) return;
        m_session->audio().with([&](Player &p) { p.setAudition(r.song->instruments[size_t(numbers[size_t(row)])]); });
        m_session->noteOn(0x40000, kNoteMiddleC, Player::kAudition);
        QTimer::singleShot(400, &d, [this] { m_session->noteOff(0x40000); });
    });
    auto *keys = new PianoKeyFilter(m_session, list);
    keys->instrument = [] { return Player::kAudition; };
    box->addWidget(list, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
    buttons->button(QDialogButtonBox::Ok)->setText("Add to my song");
    connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    box->addWidget(buttons);
    const bool ok = d.exec() == QDialog::Accepted;
    m_session->allNotesOff();
    if (!ok) return;
    for (int row = 0; row < list->count(); ++row)
        if (list->item(row)->checkState() == Qt::Checked) addInstrument(*r.song->instruments[size_t(numbers[size_t(row)])]);
}

void InstrumentPanel::duplicate()
{
    const Instrument *ins = m_session->song().instrument(m_session->instrument());
    if (!ins) return;
    Instrument copy = *ins;
    copy.name += " (copy)";
    addInstrument(copy);
}

void InstrumentPanel::rename()
{
    const int number = m_session->instrument();
    const Instrument *ins = m_session->song().instrument(number);
    if (!ins) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rename instrument", "Name:", QLineEdit::Normal, ins->name, &ok);
    if (!ok) return;
    m_session->edit("Rename instrument", ChangedInstruments, [&](Song &s) { s.editInstrument(number).name = name.trimmed(); });
}

void InstrumentPanel::remove()
{
    const int number = m_session->instrument();
    const Instrument *ins = m_session->song().instrument(number);
    if (!ins) return;
    const QString name = ins->name;
    int notes = 0;
    m_session->edit("Remove " + name, ChangedInstruments | ChangedPatterns, [&](Song &s) {
        s.instruments.erase(s.instruments.begin() + (number - 1));
        // Later instruments move up by one, so their notes must follow.
        for (int i = 0; i < int(s.patterns.size()); ++i) {
            const Pattern &old = *s.patterns[size_t(i)];
            bool uses = false;
            for (int r = 0; r < old.rows() && !uses; ++r)
                for (int c = 0; c < old.channels() && !uses; ++c) uses = old.at(r, c).instr >= number;
            if (!uses) continue;
            Pattern &p = s.editPattern(i);
            for (int r = 0; r < p.rows(); ++r)
                for (int c = 0; c < p.channels(); ++c) {
                    Cell &x = p.at(r, c);
                    if (x.instr > number) --x.instr;
                    else if (x.instr == number) {
                        x.note = kNoteNone;
                        x.instr = 0;
                        x.volCmd = VolCmd::None;
                        x.vol = 0;
                        ++notes;
                    }
                }
        }
    });
    emit message(notes ? QString("Removed \"%1\" and the %2 notes that used it. Undo brings them back.").arg(name).arg(notes) : QString("Removed \"%1\".").arg(name));
}

void InstrumentPanel::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }

void InstrumentPanel::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile()) files << u.toLocalFile();
    e->acceptProposedAction();
    addFiles(files);
}

// =============================================================== library ===

SoundLibraryDialog::SoundLibraryDialog(Session *session, QWidget *parent) : QDialog(parent), m_session(session)
{
    setWindowTitle("Sound library");
    resize(560, 560);
    auto *box = new QVBoxLayout(this);
    auto *intro = new QLabel("Click a sound to hear it, or play it with the piano keys (Z S X D C ...). Double-click to add it to your song.", this);
    intro->setWordWrap(true);
    box->addWidget(intro);
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(2);
    QTreeWidgetItem *group = nullptr;
    for (const StarterSound &s : starterSounds()) {
        if (!group || group->text(0) != s.category) {
            group = new QTreeWidgetItem(m_tree, {s.category});
            QFont f = font();
            f.setBold(true);
            group->setFont(0, f);
            group->setFirstColumnSpanned(true);
            group->setFlags(Qt::ItemIsEnabled);
        }
        auto *it = new QTreeWidgetItem(group, {s.name, s.description});
        it->setData(0, Qt::UserRole, s.id);
        it->setForeground(1, Theme::current().dim);
        it->setToolTip(1, s.description);
    }
    m_tree->expandAll();
    m_tree->resizeColumnToContents(0);
    box->addWidget(m_tree, 1);
    m_about = new QLabel(this);
    m_about->setWordWrap(true);
    m_about->setMinimumHeight(m_about->fontMetrics().height() * 2);
    box->addWidget(m_about);
    auto *buttons = new QDialogButtonBox(this);
    m_addButton = buttons->addButton("Add to my song", QDialogButtonBox::ActionRole);
    m_addButton->setIcon(makeIcon("add"));
    m_addButton->setDefault(true);
    m_addButton->setEnabled(false);
    buttons->addButton("Done", QDialogButtonBox::RejectRole);
    box->addWidget(buttons);
    Help::describe(m_tree, "Sound library", "Ready-made sounds that come with the program. The groups called \"Real\" are recordings of real instruments. You may use all of them freely in your songs.", {}, "instruments");

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { select(); });
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *it) { if (it == m_tree->currentItem()) select(); });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) { if (it->parent()) addCurrent(); });
    connect(m_addButton, &QPushButton::clicked, this, &SoundLibraryDialog::addCurrent);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *keys = new PianoKeyFilter(session, m_tree);
    keys->instrument = [] { return Player::kAudition; };
}

void SoundLibraryDialog::select()
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    const QString id = it ? it->data(0, Qt::UserRole).toString() : QString();
    m_addButton->setEnabled(!id.isEmpty());
    if (id.isEmpty()) return;
    m_about->setText(it->text(1));
    const auto &all = starterSounds();
    const auto sound = std::find_if(all.begin(), all.end(), [&](const StarterSound &s) { return s.id == id; });
    auto ins = std::make_shared<Instrument>(sound->make());
    m_session->audio().with([&](Player &p) { p.setAudition(ins); });
    m_session->noteOn(0x40000, sound->previewNote, Player::kAudition);
    QTimer::singleShot(450, this, [this] { m_session->noteOff(0x40000); });
}

void SoundLibraryDialog::addCurrent()
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    const QString id = it ? it->data(0, Qt::UserRole).toString() : QString();
    if (id.isEmpty()) return;
    emit chosen(makeStarterSound(id));
    m_about->setText(span(Theme::current().good, QString("Added \"%1\". Pick more sounds, or click Done.").arg(it->text(0))));
}

void SoundLibraryDialog::done(int r)
{
    m_session->allNotesOff();
    QDialog::done(r);
}
