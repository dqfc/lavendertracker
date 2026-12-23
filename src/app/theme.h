// Colours, icons and the application style.
#pragma once

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QString>

struct Theme {
    QColor window, panel, raised, line, text, dim, accent, accentText;
    // The four columns of a pattern. The same colours are used wherever the
    // program talks about them: headers, explanations and the manual.
    QColor note, instrument, volume, effect;
    QColor rowPlain, rowBeat, rowBar, cursor, selection, playing;
    QColor good, warn, bad;

    static const Theme &current();
    static bool isDark();
    static void apply(bool dark);
    // A stable, pleasant colour for a numbered thing (pattern, instrument).
    static QColor chip(int number);
};

// A typeface in which all characters are equally wide, as grids need: the CSS
// names for explanations, and the font for painting.
QString monoCss();
QFont monoFont();

// Icons are drawn in code so that they stay sharp and match the theme.
QIcon appIcon();
// onAccent: the icon turns dark when switched on, for buttons that light up.
QIcon makeIcon(const QString &name, bool onAccent = true);
QString span(const QColor &c, const QString &text, bool bold = false);
