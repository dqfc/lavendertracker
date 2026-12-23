#include "theme.h"

#include <QFontDatabase>
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleOption>
#include <QtMath>

static bool g_dark = true;

static Theme makeTheme(bool dark)
{
    Theme t;
    if (dark) {
        t.window = "#1c1826"; t.panel = "#252033"; t.raised = "#322b45"; t.line = "#443a5e";
        t.text = "#ece7f8"; t.dim = "#a59bbd"; t.accent = "#b79ff5"; t.accentText = "#1c1826";
        t.note = "#f4efff"; t.instrument = "#7fd8cc"; t.volume = "#b4dd7e"; t.effect = "#f7b27a";
        t.rowPlain = "#1c1826"; t.rowBeat = "#241f31"; t.rowBar = "#302944";
        t.cursor = "#b79ff5"; t.selection = QColor(150, 120, 240, 90); t.playing = "#54418a";
        t.good = "#8fd694"; t.warn = "#f2cc6b"; t.bad = "#f08a8a";
    } else {
        t.window = "#fbf9ff"; t.panel = "#f1ecfa"; t.raised = "#e4dcf5"; t.line = "#c9bde3";
        t.text = "#2b2340"; t.dim = "#6c6188"; t.accent = "#7350cf"; t.accentText = "#ffffff";
        t.note = "#2b2340"; t.instrument = "#0b756d"; t.volume = "#46700d"; t.effect = "#a8480f";
        t.rowPlain = "#fbf9ff"; t.rowBeat = "#f2edfb"; t.rowBar = "#e4dbf6";
        t.cursor = "#7350cf"; t.selection = QColor(115, 80, 207, 55); t.playing = "#cdbdf3";
        t.good = "#2f7d36"; t.warn = "#8a6200"; t.bad = "#b3261e";
    }
    return t;
}

static Theme g_theme = makeTheme(true);

const Theme &Theme::current() { return g_theme; }
bool Theme::isDark() { return g_dark; }

QColor Theme::chip(int number)
{
    // Golden-angle steps around the colour wheel keep neighbours distinct.
    const int hue = int(262 + number * 137.508) % 360;
    return g_dark ? QColor::fromHsl(hue, 110, 150) : QColor::fromHsl(hue, 120, 120);
}

QString span(const QColor &c, const QString &text, bool bold)
{
    return QString("<span style=\"color:%1;%2\">%3</span>").arg(c.name(), bold ? "font-weight:bold;" : "", text);
}

// Fusion, with check boxes and radio buttons that can be seen on a dark window.
class LavenderStyle : public QProxyStyle {
public:
    LavenderStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override
    {
        if (e != PE_IndicatorCheckBox && e != PE_IndicatorRadioButton && e != PE_IndicatorItemViewItemCheck) { QProxyStyle::drawPrimitive(e, o, p, w); return; }
        const Theme &t = Theme::current();
        const bool on = o->state & State_On, enabled = o->state & State_Enabled;
        const double size = std::min(o->rect.width(), o->rect.height()) - 1.0;
        const QRectF r(o->rect.x() + 0.5, o->rect.center().y() - size / 2 + 0.5, size, size);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (!enabled) p->setOpacity(0.45);
        const bool lit = enabled && (o->state & (State_MouseOver | State_HasFocus));
        p->setPen(QPen(on || lit ? t.accent : t.dim, 1.3));
        p->setBrush(on ? t.accent : t.window);
        if (e == PE_IndicatorRadioButton) {
            p->drawEllipse(r);
            if (on) { p->setPen(Qt::NoPen); p->setBrush(t.accentText); p->drawEllipse(r.center(), size * 0.2, size * 0.2); }
        } else {
            p->drawRoundedRect(r, 3, 3);
            if (on) {
                p->setPen(QPen(t.accentText, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF at = r.topLeft();
                const QPointF tick[3] = {at + QPointF(size * 0.24, size * 0.52), at + QPointF(size * 0.43, size * 0.72), at + QPointF(size * 0.77, size * 0.3)};
                p->drawPolyline(tick, 3);
            }
        }
        p->restore();
    }
};

void Theme::apply(bool dark)
{
    g_dark = dark;
    g_theme = makeTheme(dark);
    const Theme &t = g_theme;
    if (!qApp->property("lavenderStyle").toBool()) {
        QApplication::setStyle(new LavenderStyle);
        qApp->setProperty("lavenderStyle", true);
    }
    QPalette p;
    p.setColor(QPalette::Window, t.panel);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.window);
    p.setColor(QPalette::AlternateBase, t.panel);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::Button, t.raised);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::BrightText, t.bad);
    p.setColor(QPalette::Highlight, t.accent);
    p.setColor(QPalette::HighlightedText, t.accentText);
    p.setColor(QPalette::Link, t.accent);
    p.setColor(QPalette::LinkVisited, t.accent);
    p.setColor(QPalette::ToolTipBase, t.raised);
    p.setColor(QPalette::ToolTipText, t.text);
    p.setColor(QPalette::PlaceholderText, t.dim);
    p.setColor(QPalette::Light, t.raised.lighter(115));
    p.setColor(QPalette::Midlight, t.raised);
    p.setColor(QPalette::Mid, t.line);
    p.setColor(QPalette::Dark, t.line.darker(120));
    p.setColor(QPalette::Shadow, dark ? QColor("#0e0c14") : QColor("#a99cc8"));
    QColor off = t.dim;
    off.setAlpha(130);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, off);
    qApp->setPalette(p);

    const auto n = [](const QColor &c) { return c.name(); };
    QString css = QStringLiteral(R"(
QToolTip { background: @raised; color: @text; border: 1px solid @accent; padding: 6px; }
QMainWindow, QDialog { background: @panel; }
QMenuBar { background: @panel; } QMenuBar::item { padding: 5px 10px; border-radius: 4px; }
QMenuBar::item:selected, QMenu::item:selected { background: @accent; color: @accentText; }
QMenu { background: @panel; border: 1px solid @line; padding: 4px; }
QMenu::item { padding: 5px 26px 5px 26px; border-radius: 4px; }
QMenu::item:disabled { color: @dim; } QMenu::item:disabled:selected { background: @raised; }
QMenu::separator { height: 1px; background: @line; margin: 4px 8px; }
QToolBar { background: @panel; border: none; border-bottom: 1px solid @line; spacing: 4px; padding: 4px; }
QToolBar::separator { background: @line; width: 1px; margin: 6px 5px; }
QStatusBar { background: @panel; border-top: 1px solid @line; } QStatusBar::item { border: none; }
QPushButton, QToolButton { background: @raised; border: 1px solid @line; border-radius: 5px; padding: 5px 10px; }
QToolBar QToolButton { background: transparent; border: 1px solid transparent; padding: 4px 7px; }
QPushButton:hover, QToolButton:hover { border-color: @accent; }
QPushButton:pressed, QToolButton:pressed { background: @line; }
QPushButton:checked, QToolButton:checked { background: @accent; color: @accentText; border-color: @accent; }
QPushButton:default { border-color: @accent; }
QPushButton:disabled, QToolButton:disabled { color: @dim; background: transparent; border-color: @line; }
QToolBar QToolButton:disabled { border-color: transparent; }
QPushButton:focus, QToolButton:focus { border-color: @accent; }
QPushButton::menu-indicator { subcontrol-position: right center; right: 6px; }
QToolButton::menu-indicator { image: none; }
QLineEdit, QPlainTextEdit, QTextBrowser, QListWidget, QTreeWidget, QTableWidget, QListView {
  background: @window; border: 1px solid @line; border-radius: 5px; padding: 3px; selection-background-color: @accent; selection-color: @accentText; }
QLineEdit:focus, QPlainTextEdit:focus, QListWidget:focus, QTreeWidget:focus { border-color: @accent; }
QListWidget::item, QTreeWidget::item { padding: 4px 3px; border-radius: 4px; }
QListWidget::item:selected, QTreeWidget::item:selected { background: @accent; color: @accentText; }
QListWidget::item:hover:!selected, QTreeWidget::item:hover:!selected { background: @raised; }
QHeaderView::section { background: @raised; border: none; border-right: 1px solid @line; padding: 5px; }
QTabWidget::pane { border: 1px solid @line; border-radius: 0; top: -1px; }
QTabBar::tab { background: transparent; color: @dim; padding: 8px 18px; border: 1px solid transparent; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: @text; } QTabBar::tab:selected { color: @text; border-bottom: 2px solid @accent; }
QGroupBox { border: 1px solid @line; border-radius: 7px; margin-top: 10px; padding: 10px 8px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; color: @accent; font-weight: bold; }
QGroupBox::indicator { width: 14px; height: 14px; }
QDockWidget { titlebar-close-icon: none; } QDockWidget::title { background: @panel; padding: 6px 8px; border-bottom: 1px solid @line; }
QMainWindow::separator { background: @line; width: 1px; height: 1px; }
QScrollBar:vertical { background: @panel; width: 12px; } QScrollBar:horizontal { background: @panel; height: 12px; }
QScrollBar::handle { background: @line; border-radius: 4px; margin: 2px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: @accent; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; } QScrollBar::add-page, QScrollBar::sub-page { background: none; }
QSlider::groove:horizontal { height: 4px; background: @line; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @accent; width: 14px; margin: -5px 0; border-radius: 7px; }
QSlider::groove:vertical { width: 4px; background: @line; border-radius: 2px; }
QSlider::add-page:vertical { background: @accent; border-radius: 2px; }
QSlider::handle:vertical { background: @accent; height: 14px; margin: 0 -5px; border-radius: 7px; }
QSlider::handle:disabled { background: @dim; } QSlider::sub-page:horizontal:disabled, QSlider::add-page:vertical:disabled { background: @line; }
QSlider::handle:focus { background: @text; }
QProgressBar { border: 1px solid @line; border-radius: 5px; text-align: center; background: @window; } QProgressBar::chunk { background: @accent; border-radius: 4px; }
QLabel[dim="true"] { color: @dim; }
QLabel[heading="true"] { font-weight: bold; font-size: 15px; }
QFrame[card="true"] { background: @window; border: 1px solid @line; border-radius: 8px; }
)");
    // Longer names first, so that @accentText is not read as @accent + "Text".
    css.replace("@accentText", n(t.accentText)).replace("@accent", n(t.accent)).replace("@window", n(t.window))
       .replace("@panel", n(t.panel)).replace("@raised", n(t.raised)).replace("@line", n(t.line))
       .replace("@text", n(t.text)).replace("@dim", n(t.dim));
    qApp->setStyleSheet(css);
}

// ---------------------------------------------------------------- icons ---

static void drawIcon(QPainter &p, const QString &name, const QColor &c, const QColor &accent)
{
    // Everything is drawn on a 24 x 24 grid.
    QPen pen(c, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const auto fill = [&](const QPainterPath &path, const QColor &col) { p.fillPath(path, col); };
    const auto triangle = [](double x, double y, double w, double h) {
        QPainterPath t;
        t.moveTo(x, y); t.lineTo(x + w, y + h / 2); t.lineTo(x, y + h); t.closeSubpath();
        return t;
    };
    const auto text = [&](const QString &s) {
        QFont f = p.font();
        f.setPixelSize(17);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(0, 0, 24, 24), Qt::AlignCenter, s);
    };
    if (name == "play-song") {
        fill(triangle(7, 4, 13, 16), accent);
        p.drawLine(4, 5, 4, 19);
    } else if (name == "play-pattern") {
        fill(triangle(9, 7.5, 7.5, 9), accent);
        p.drawArc(QRectF(3, 3, 18, 18), 60 * 16, 290 * 16);
        QPainterPath head;
        head.moveTo(13.2, 0.8); head.lineTo(18.6, 3.6); head.lineTo(13.6, 7.2); head.closeSubpath();
        fill(head, c);
    } else if (name == "play-cursor") {
        fill(triangle(10, 5, 11, 14), accent);
        for (int y : {6, 12, 18}) p.drawLine(3, y, 6, y);
    } else if (name == "stop") {
        QPainterPath r; r.addRoundedRect(QRectF(5, 5, 14, 14), 2, 2);
        fill(r, c);
    } else if (name == "write") {
        QPainterPath b; b.moveTo(4, 20); b.lineTo(5.5, 14.5); b.lineTo(15.5, 4.5); b.lineTo(19.5, 8.5); b.lineTo(9.5, 18.5); b.closeSubpath();
        p.drawPath(b);
        p.drawLine(QPointF(13, 7), QPointF(17, 11));
    } else if (name == "follow") {
        p.drawLine(4, 12, 20, 12);
        QPainterPath a; a.moveTo(12, 2); a.lineTo(15, 7); a.lineTo(9, 7); a.closeSubpath();
        QPainterPath b; b.moveTo(12, 22); b.lineTo(15, 17); b.lineTo(9, 17); b.closeSubpath();
        fill(a, c); fill(b, c);
    } else if (name == "repeat") {
        p.drawLine(6, 7, 17, 7); p.drawLine(18, 17, 7, 17);
        p.drawLine(6, 7, 4, 9); p.drawLine(4, 9, 4, 12);
        p.drawLine(18, 17, 20, 15); p.drawLine(20, 15, 20, 12);
        fill(triangle(16, 3.2, 6, 7.6), c);
        QPainterPath a; a.moveTo(8, 13.2); a.lineTo(2, 17); a.lineTo(8, 20.8); a.closeSubpath(); fill(a, c);
    } else if (name == "new") {
        p.drawRoundedRect(QRectF(5, 3, 14, 18), 2, 2); p.drawLine(12, 9, 12, 15); p.drawLine(9, 12, 15, 12);
    } else if (name == "open") {
        QPainterPath f; f.moveTo(3, 19); f.lineTo(3, 5); f.lineTo(9, 5); f.lineTo(11, 8); f.lineTo(20, 8); f.lineTo(20, 19); f.closeSubpath(); p.drawPath(f);
    } else if (name == "save") {
        p.drawRoundedRect(QRectF(4, 4, 16, 16), 2, 2); p.drawRect(QRectF(8, 13, 8, 7)); p.drawRect(QRectF(8, 4, 7, 5));
    } else if (name == "undo" || name == "redo") {
        if (name == "redo") { p.translate(24, 0); p.scale(-1, 1); }
        QPainterPath a; a.moveTo(6, 9); a.cubicTo(12, 4, 21, 8, 19, 18); p.drawPath(a);
        QPainterPath h; h.moveTo(4, 3.5); h.lineTo(4.4, 11.4); h.lineTo(11.6, 9.4); h.closeSubpath(); fill(h, c);
    } else if (name == "help") {
        p.drawEllipse(QRectF(2.5, 2.5, 19, 19)); text("?");
    } else if (name == "add") {
        p.drawLine(12, 5, 12, 19); p.drawLine(5, 12, 19, 12);
    } else if (name == "remove") {
        p.drawLine(6, 6, 18, 18); p.drawLine(18, 6, 6, 18);
    } else if (name == "duplicate") {
        p.drawRoundedRect(QRectF(4, 4, 11, 11), 2, 2); p.drawRoundedRect(QRectF(9, 9, 11, 11), 2, 2);
    } else if (name == "up" || name == "down" || name == "left" || name == "right") {
        p.translate(12, 12); p.rotate(name == "up" ? 0 : name == "right" ? 90 : name == "down" ? 180 : 270);
        QPainterPath a; a.moveTo(-6, 3); a.lineTo(0, -3); a.lineTo(6, 3); p.drawPath(a);
    } else if (name == "volume") {
        QPainterPath s; s.moveTo(3, 9); s.lineTo(7, 9); s.lineTo(12, 5); s.lineTo(12, 19); s.lineTo(7, 15); s.lineTo(3, 15); s.closeSubpath(); fill(s, c);
        p.drawArc(QRectF(11, 8, 6, 8), -60 * 16, 120 * 16); p.drawArc(QRectF(11, 5, 10, 14), -60 * 16, 120 * 16);
    } else if (name == "library") {
        p.drawLine(9, 5, 9, 17); p.drawLine(9, 5, 19, 3); p.drawLine(19, 3, 19, 15);
        p.setBrush(accent); p.setPen(Qt::NoPen); p.drawEllipse(QRectF(3.5, 14.5, 7, 5.5)); p.drawEllipse(QRectF(13.5, 12.5, 7, 5.5));
    } else if (name == "pattern") {
        for (int y = 4; y <= 20; y += 5) for (int x = 4; x <= 14; x += 8) p.drawLine(x, y, x + 5, y);
    } else if (name == "search") {
        p.drawEllipse(QPointF(10, 10), 6, 6); p.drawLine(QPointF(14.7, 14.7), QPointF(20, 20));
    } else if (name == "wave") {
        QPainterPath w; w.moveTo(2, 12); w.cubicTo(5, -2, 8, -2, 12, 12); w.cubicTo(16, 26, 19, 26, 22, 12); p.drawPath(w);
    } else if (name == "envelope") {
        QPainterPath e; e.moveTo(3, 20); e.lineTo(8, 5); e.lineTo(13, 11); e.lineTo(18, 11); e.lineTo(21, 20); p.drawPath(e);
    } else if (name == "mixer") {
        for (int i = 0; i < 3; ++i) { const int x = 5 + i * 7; p.drawLine(x, 3, x, 21); }
        p.setBrush(accent); p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(2, 13, 6, 4), 1, 1); p.drawRoundedRect(QRectF(9, 6, 6, 4), 1, 1); p.drawRoundedRect(QRectF(16, 10, 6, 4), 1, 1);
    }
}

// Draws the icon with whatever theme is active at that moment, so that icons
// follow when the user switches between dark and light.
class ThemeIcon : public QIconEngine {
public:
    ThemeIcon(QString name, bool onAccent) : m_name(std::move(name)), m_onAccent(onAccent) {}
    QIconEngine *clone() const override { return new ThemeIcon(m_name, m_onAccent); }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(), size), mode, state);
        return pm;
    }
    void paint(QPainter *p, const QRect &r, QIcon::Mode mode, QIcon::State state) override
    {
        const Theme &t = Theme::current();
        QColor c = t.text, accent = t.accent;
        if (mode == QIcon::Disabled) { c = t.dim; c.setAlpha(110); accent = c; }
        else if (state == QIcon::On && m_onAccent) c = accent = t.accentText;
        const double scale = std::min(r.width(), r.height()) / 24.0;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(r.x() + (r.width() - 24 * scale) / 2, r.y() + (r.height() - 24 * scale) / 2);
        p->scale(scale, scale);
        drawIcon(*p, m_name, c, accent);
        p->restore();
    }

private:
    QString m_name;
    bool m_onAccent;
};

QIcon makeIcon(const QString &name, bool onAccent) { return QIcon(new ThemeIcon(name, onAccent)); }

#ifdef Q_OS_WIN
// Windows does not know the name "monospace". Consolas is part of it.
QString monoCss() { return "Consolas,'Courier New',monospace"; }
QFont monoFont()
{
    QFont f("Consolas");
    f.setStyleHint(QFont::Monospace);
    return f;
}
#else
QString monoCss() { return "monospace"; }
QFont monoFont() { return QFontDatabase::systemFont(QFontDatabase::FixedFont); }
#endif

QIcon appIcon()
{
    // A sprig of lavender whose flowers are the notes of a pattern.
    QIcon icon;
    for (int size : {32, 64, 128, 256}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 64.0, size / 64.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#2a2340"));
        p.drawRoundedRect(QRectF(2, 2, 60, 60), 14, 14);
        p.setPen(QPen(QColor("#7fbf8f"), 3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(32, 56, 32, 20);
        p.setPen(Qt::NoPen);
        const QColor petals[3] = {"#cdb8ff", "#b79ff5", "#9a7cf0"};
        for (int i = 0; i < 6; ++i) {
            const double y = 10 + i * 6.4, w = 8 + i * 1.1;
            p.setBrush(petals[i % 3]);
            p.drawRoundedRect(QRectF(31 - w, y, w, 4.6), 2.2, 2.2);
            p.setBrush(petals[(i + 1) % 3]);
            p.drawRoundedRect(QRectF(33, y + 2, w, 4.6), 2.2, 2.2);
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}
