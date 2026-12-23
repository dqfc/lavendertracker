#include "piano_keys.h"

#include <QKeyEvent>
#include <QSettings>

namespace {

struct PianoKey {
    int scan;                                  // PC keyboard scan code (set 1)
    int qt;                                    // the key on a QWERTY layout
    int offset;
    const char *qwerty, *qwertz, *azerty;
};

const PianoKey kKeys[] = {
    {0x2C, Qt::Key_Z, 0, "Z", "Y", "W"},      {0x1F, Qt::Key_S, 1, "S", "S", "S"},  {0x2D, Qt::Key_X, 2, "X", "X", "X"},
    {0x20, Qt::Key_D, 3, "D", "D", "D"},      {0x2E, Qt::Key_C, 4, "C", "C", "C"},  {0x2F, Qt::Key_V, 5, "V", "V", "V"},
    {0x22, Qt::Key_G, 6, "G", "G", "G"},      {0x30, Qt::Key_B, 7, "B", "B", "B"},  {0x23, Qt::Key_H, 8, "H", "H", "H"},
    {0x31, Qt::Key_N, 9, "N", "N", "N"},      {0x24, Qt::Key_J, 10, "J", "J", "J"}, {0x32, Qt::Key_M, 11, "M", "M", ","},
    {0x33, Qt::Key_Comma, 12, ",", ",", ";"}, {0x26, Qt::Key_L, 13, "L", "L", "L"}, {0x34, Qt::Key_Period, 14, ".", ".", ":"},
    {0x27, Qt::Key_Semicolon, 15, ";", u8"Ö", "M"}, {0x35, Qt::Key_Slash, 16, "/", "-", "!"},
    {0x10, Qt::Key_Q, 12, "Q", "Q", "A"},     {0x03, Qt::Key_2, 13, "2", "2", u8"É"}, {0x11, Qt::Key_W, 14, "W", "W", "Z"},
    {0x04, Qt::Key_3, 15, "3", "3", "\""},    {0x12, Qt::Key_E, 16, "E", "E", "E"}, {0x13, Qt::Key_R, 17, "R", "R", "R"},
    {0x06, Qt::Key_5, 18, "5", "5", "("},     {0x14, Qt::Key_T, 19, "T", "T", "T"}, {0x07, Qt::Key_6, 20, "6", "6", "-"},
    {0x15, Qt::Key_Y, 21, "Y", "Z", "Y"},     {0x08, Qt::Key_7, 22, "7", "7", u8"È"}, {0x16, Qt::Key_U, 23, "U", "U", "U"},
    {0x17, Qt::Key_I, 24, "I", "I", "I"},     {0x0A, Qt::Key_9, 25, "9", "9", u8"Ç"}, {0x18, Qt::Key_O, 26, "O", "O", "O"},
    {0x0B, Qt::Key_0, 27, "0", "0", u8"À"},   {0x19, Qt::Key_P, 28, "P", "P", "P"},
};

int scanCode(const QKeyEvent *e)
{
#if defined(Q_OS_WIN)
    return int(e->nativeScanCode());
#elif defined(Q_OS_MACOS)
    Q_UNUSED(e);
    return 0;                                  // not provided there
#else
    // X11 and Wayland report the evdev code plus 8; for the letter and digit
    // block that equals the PC scan code plus 8.
    return e->nativeScanCode() > 8 ? int(e->nativeScanCode()) - 8 : 0;
#endif
}

} // namespace

namespace PianoKeys {

int offsetFor(const QKeyEvent *e)
{
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier | Qt::KeypadModifier)) return -1;
    const int scan = scanCode(e);
    for (const PianoKey &k : kKeys)
        if (scan ? k.scan == scan : k.qt == e->key()) return k.offset;
    return -1;
}

int noteFor(const QKeyEvent *e, int octave)
{
    const int offset = offsetFor(e);
    if (offset < 0) return 0;
    const int note = octave * 12 + offset + 1;
    return note <= 120 ? note : 0;
}

QStringList labels(int offset)
{
    const QString l = layout();
    QStringList out;
    for (const PianoKey &k : kKeys)
        if (k.offset == offset) out << QString::fromUtf8(l == "AZERTY" ? k.azerty : l == "QWERTZ" ? k.qwertz : k.qwerty);
    return out;
}

QStringList layouts() { return {"QWERTY", "QWERTZ", "AZERTY"}; }

static QString g_layout;

QString layout()
{
    if (g_layout.isEmpty()) g_layout = QSettings().value("keyboardLayout", "QWERTY").toString();
    return g_layout;
}

void setLayout(const QString &name)
{
    g_layout = name;
    QSettings().setValue("keyboardLayout", name);
}

int keyId(const QKeyEvent *e)
{
    const int scan = scanCode(e);
    return scan ? scan : 0x10000 + e->key();
}

}
