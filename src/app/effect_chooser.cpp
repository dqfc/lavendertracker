#include "effect_chooser.h"

#include "../core/effects.h"
#include "../core/starter_sounds.h"
#include "controls.h"
#include "help.h"
#include "pattern_view.h"
#include "session.h"
#include "theme.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

EffectChooser::EffectChooser(Session *session, PatternView *view, QWidget *parent) : QDialog(parent), m_session(session), m_view(view)
{
    setWindowTitle("Choose an effect");
    resize(820, 560);
    auto *box = new QVBoxLayout(this);
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    box->addLayout(row, 1);

    auto *left = new QVBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Search, e.g. \"fade\", \"wobble\" or \"D\"");
    m_search->setClearButtonEnabled(true);
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(2);
    left->addWidget(m_search);
    left->addWidget(m_tree, 1);
    row->addLayout(left, 5);

    auto *right = new QVBoxLayout;
    const auto label = [&](bool dim = false) {
        auto *l = new QLabel(this);
        l->setWordWrap(true);
        l->setProperty("dim", dim);
        right->addWidget(l);
        return l;
    };
    m_name = label();
    m_name->setProperty("heading", true);
    m_summary = label();
    m_details = label(true);
    auto *slot = new QWidget(this);
    m_fieldSlot = new QFormLayout(slot);
    m_fieldSlot->setContentsMargins(0, 6, 0, 6);
    right->addWidget(slot);
    m_code = label();
    m_meaning = label();
    right->addStretch(1);
    m_listen = new QPushButton("Listen", this);
    m_listen->setIcon(makeIcon("play-song"));
    right->addWidget(m_listen, 0, Qt::AlignLeft);
    row->addLayout(right, 6);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_ok = buttons->addButton("Put it in the pattern", QDialogButtonBox::AcceptRole);
    m_ok->setDefault(true);
    auto *none = buttons->addButton("Remove effect", QDialogButtonBox::DestructiveRole);
    auto *help = buttons->addButton("How effects work", QDialogButtonBox::HelpRole);
    box->addWidget(buttons);

    Help::describe(m_search, "Search", "Type a word that describes what you want to happen, or an effect letter.", {}, "effects");
    Help::describe(m_tree, "All effects", "Grouped by what they change. Pick one to see what it does.", {}, "effects");
    Help::describe(m_listen, "Listen", "Plays a short example: your note without the effect, then with it.", {}, "effects");
    Help::describe(none, "Remove effect", "Clears the effect from this cell or the selected rows.", {}, "effects");

    connect(m_search, &QLineEdit::textChanged, this, &EffectChooser::fillList);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
        const EffectInfo *info = it ? findEffectById(it->data(0, Qt::UserRole).toString()) : nullptr;
        if (info && info != m_info) show(info, info->defaultParam());
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) { if (it->parent()) accept(); });
    connect(m_listen, &QPushButton::clicked, this, &EffectChooser::listen);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(none, &QPushButton::clicked, this, [this] { m_info = nullptr; m_view->setEffect(0, 0); reject(); });
    connect(help, &QPushButton::clicked, this, [this] { reject(); emit manualRequested("effects"); });

    fillList({});
    const Cell &c = view->cellUnderCursor();
    const EffectInfo *now = c.effect ? findEffect(c.effectLetter(), c.param) : findEffectById("volume-down");
    show(now ? now : findEffectById("volume-down"), c.effect ? c.param : findEffectById("volume-down")->defaultParam());
    m_search->setFocus();
}

void EffectChooser::select(const QString &id)
{
    if (const EffectInfo *info = findEffectById(id)) show(info, info->defaultParam());
}

void EffectChooser::fillList(const QString &filter)
{
    const QSignalBlocker block(m_tree);
    m_tree->clear();
    const QString f = filter.trimmed();
    QTreeWidgetItem *first = nullptr, *selected = nullptr;
    for (const QString &category : effectCategories()) {
        QTreeWidgetItem *group = nullptr;
        for (const EffectInfo *info : effectsIn(category)) {
            const EffectInfo &e = *info;
            const bool letterMatch = f.size() == 1 && f.compare(QString(QChar(e.letter)), Qt::CaseInsensitive) == 0;
            const bool textMatch = f.size() != 1 && (e.name + ' ' + e.summary + ' ' + e.details + ' ' + e.tip).contains(f, Qt::CaseInsensitive);
            if (!f.isEmpty() && !letterMatch && !textMatch) continue;
            if (!group) {
                group = new QTreeWidgetItem(m_tree, {category});
                QFont bold = font();
                bold.setBold(true);
                group->setFont(0, bold);
                group->setFlags(Qt::ItemIsEnabled);
                group->setExpanded(true);
            }
            auto *it = new QTreeWidgetItem(group, {e.name, QString(QChar(e.letter))});
            it->setData(0, Qt::UserRole, e.id);
            it->setForeground(1, Theme::current().effect);
            it->setToolTip(0, e.summary);
            if (!first) first = it;
            if (m_info && e.id == m_info->id) selected = it;
        }
    }
    m_tree->resizeColumnToContents(1);
    m_tree->setColumnWidth(0, 270);
    if (selected) m_tree->setCurrentItem(selected);
    else if (first && !f.isEmpty()) {
        m_tree->setCurrentItem(first);
        const EffectInfo *info = findEffectById(first->data(0, Qt::UserRole).toString());
        show(info, info->defaultParam());
    }
}

void EffectChooser::show(const EffectInfo *info, int value)
{
    m_info = info;
    const QString color = Theme::current().effect.name();
    m_name->setText(QString("%1 &nbsp;<span style=\"color:%2\">%3</span>").arg(info->name.toHtmlEscaped(), color, QChar(info->letter)));
    m_summary->setText(info->summary);
    m_details->setText(info->details + "\n\nTip: " + info->tip);
    m_sliders.clear();
    delete m_fieldBox;
    m_fieldBox = new QWidget(this);
    auto *form = new QFormLayout(m_fieldBox);
    form->setContentsMargins(0, 0, 0, 0);
    for (const EffectField &f : info->fields) {
        auto *s = new ValueSlider(f.min, f.max, m_fieldBox);
        const int mask = f.shift ? 0x0F : (f.max > 15 ? 0xFF : 0x0F);
        s->setValue(value >> f.shift & mask);
        form->addRow(f.label, s);
        if (!f.lowText.isEmpty() || !f.highText.isEmpty()) {
            auto *ends = new QLabel(QString("<table width=\"100%\"><tr><td>%1</td><td align=\"right\">%2</td></tr></table>").arg(f.lowText, f.highText), m_fieldBox);
            ends->setProperty("dim", true);
            form->addRow(QString(), ends);
        }
        Help::describe(s, f.label, QString("Drag to change this part of the effect%1.").arg(f.lowText.isEmpty() ? QString() : QString(", from \"%1\" to \"%2\"").arg(f.lowText, f.highText)));
        connect(s, &ValueSlider::edited, this, &EffectChooser::updateCode);
        m_sliders.push_back(s);
    }
    m_fieldSlot->addRow(m_fieldBox);
    updateCode();
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
        if ((*it)->data(0, Qt::UserRole).toString() == info->id) {
            const QSignalBlocker b(m_tree);
            m_tree->setCurrentItem(*it);
        }
}

int EffectChooser::param() const
{
    int p = m_info->value;
    for (size_t i = 0; i < m_sliders.size(); ++i) p |= m_sliders[i]->value() << m_info->fields[i].shift;
    return p & 0xFF;
}

void EffectChooser::updateCode()
{
    const int speed = m_session->song().speed;
    m_code->setText(QString("This is written as <b style=\"color:%1;font-family:" + monoCss() + ";font-size:20px;\">%2</b>").arg(Theme::current().effect.name(), effectCode(m_info->letter, param())));
    m_meaning->setText(describeEffect(m_info->letter, param(), speed));
}

// Builds a tiny song: a held note, plain in the first half and with the effect
// in the second.
void EffectChooser::listen()
{
    auto demo = std::make_shared<Song>(Song::makeEmpty(1, 32));
    const Song &song = m_session->song();
    demo->speed = song.speed;
    demo->tempo = song.tempo;
    demo->mixVolume = 90;
    const Cell &here = m_view->cellUnderCursor();
    const Instrument *ins = song.instrument(here.instr ? here.instr : m_session->instrument());
    demo->addInstrument(ins && ins->hasSound() ? *ins : makeStarterSound("softlead"));
    Pattern &p = demo->editPattern(0);
    const int note = isRealNote(here.note) ? here.note : kNoteMiddleC;
    const char letter = m_info->letter;
    const bool restarts = QByteArray("OQX").contains(letter) || m_info->id.startsWith("note-") || m_info->id == "retrigger";
    for (int start : {0, 16}) {
        p.at(start, 0).note = uint8_t(note);
        p.at(start, 0).instr = 1;
        for (int r = start + 4; restarts && r < start + 16; r += 4) { p.at(r, 0).note = uint8_t(note); p.at(r, 0).instr = 1; }
    }
    if (letter == 'G' || letter == 'L') { p.at(8, 0).note = p.at(24, 0).note = uint8_t(std::min(note + 7, 120)); p.at(8, 0).instr = p.at(24, 0).instr = 1; }
    if (letter == 'K') p.at(17, 0).setEffect('H', 0x46);
    if (letter == 'L') p.at(23, 0).setEffect('G', 0x10);
    if (m_info->id == "volume-up") for (int r : {0, 16}) { p.at(r, 0).volCmd = VolCmd::Volume; p.at(r, 0).vol = 10; }
    const int from = letter == 'G' || letter == 'L' ? 24 : restarts ? 16 : 18;
    const int step = restarts ? 4 : 1, until = letter == 'A' || letter == 'T' || letter == 'B' || letter == 'C' ? from + 1 : 28;
    if (letter != 'B' && letter != 'C')        // jumps would only confuse things here
        for (int r = from; r < until; r += step) p.at(r, 0).setEffect(letter, param());
    p.at(30, 0).note = kNoteOff;
    m_session->playExample(demo);
}

void EffectChooser::done(int r)
{
    m_session->stop();
    if (r == Accepted && m_info) m_view->setEffect(m_info->letter, param());
    QDialog::done(r);
}

// ================================================================= chords ===

struct ChordInfo { const char *name, *about; std::vector<int> notes; };

static const std::vector<ChordInfo> &chords()
{
    static const std::vector<ChordInfo> list = {
        {"Major", "Happy and bright. The most common chord.", {0, 4, 7}},
        {"Minor", "Sad or serious.", {0, 3, 7}},
        {"Power chord", "Strong and neutral: neither happy nor sad. Fits almost anywhere.", {0, 7, 12}},
        {"Seventh", "Wants to move on to another chord. Blues and funk.", {0, 4, 7, 10}},
        {"Major seventh", "Dreamy and relaxed.", {0, 4, 7, 11}},
        {"Minor seventh", "Smooth and mellow. Common in house and jazz.", {0, 3, 7, 10}},
        {"Suspended (sus4)", "Open and waiting. Often followed by the major chord.", {0, 5, 7}},
        {"Suspended (sus2)", "Open and airy.", {0, 2, 7}},
        {"Diminished", "Tense and spooky. Use for suspense.", {0, 3, 6}},
        {"Augmented", "Strange and floating.", {0, 4, 8}},
        {"Add nine", "A major chord with some sparkle on top.", {0, 4, 7, 14}},
    };
    return list;
}

ChordDialog::ChordDialog(Session *session, PatternView *view, QWidget *parent) : QDialog(parent), m_session(session), m_view(view)
{
    const Cell &c = view->cellUnderCursor();
    m_root = isRealNote(c.note) ? c.note : std::min(120, session->octave() * 12 + 1);
    setWindowTitle("Insert a chord");
    resize(420, 480);
    auto *box = new QVBoxLayout(this);
    auto *intro = new QLabel(QString("A chord is several notes at once. This one is built on <b>%1</b>%2. Click a kind of chord to hear it.").arg(noteName(m_root), isRealNote(c.note) ? ", the note under the cursor" : ""), this);
    intro->setWordWrap(true);
    box->addWidget(intro);
    m_list = new QListWidget(this);
    for (const ChordInfo &i : chords()) m_list->addItem(i.name);
    box->addWidget(m_list, 1);
    m_about = new QLabel(this);
    m_about->setWordWrap(true);
    box->addWidget(m_about);
    m_spread = new QRadioButton("Real chord: one note in each channel to the right", this);
    m_arpeggio = new QRadioButton("Fake chord: one channel, using the arpeggio effect (J)", this);
    m_spread->setChecked(true);
    box->addWidget(m_spread);
    box->addWidget(m_arpeggio);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    buttons->addButton("Insert", QDialogButtonBox::AcceptRole)->setDefault(true);
    box->addWidget(buttons);
    Help::describe(m_list, "Kinds of chord", "Each has its own mood. Click to listen.", {}, "music");
    Help::describe(m_spread, "Real chord", "A channel can only play one note, so the notes are written side by side in several channels. Sounds full and natural.", {}, "music");
    Help::describe(m_arpeggio, "Fake chord", "Switches between the notes so quickly that they blur into a chord. Uses only one channel and sounds like an old game console. Only the first three notes are used.", {}, "music");
    connect(m_list, &QListWidget::currentRowChanged, this, &ChordDialog::listen);
    connect(m_list, &QListWidget::itemClicked, this, &ChordDialog::listen);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    { const QSignalBlocker b(m_list); m_list->setCurrentRow(0); }
    m_about->setText(chords()[0].about);
}

void ChordDialog::listen()
{
    const ChordInfo &c = chords()[size_t(std::max(0, m_list->currentRow()))];
    m_about->setText(c.about);
    m_session->allNotesOff();
    for (size_t i = 0; i < c.notes.size(); ++i) m_session->noteOn(0x60000 + int(i), std::min(m_root + c.notes[i], 120));
    QTimer::singleShot(900, this, [this] { m_session->allNotesOff(); });
}

void ChordDialog::done(int r)
{
    m_session->allNotesOff();
    if (r == Accepted) m_view->insertChord(chords()[size_t(std::max(0, m_list->currentRow()))].notes, m_arpeggio->isChecked());
    QDialog::done(r);
}
