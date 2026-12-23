// Built-in help for every control.
//
// Help::describe() gives a widget a title and an explanation. From then on:
//   * hovering shows them as a tooltip, with the current shortcut;
//   * the Helper panel shows them too, with a link to the manual;
//   * Shift+F1 ("What's this?") works on it.
// A test checks that no control in the main window was forgotten.
#pragma once

#include <QObject>
#include <QString>

class Commands;
class QWidget;

class Help : public QObject {
    Q_OBJECT
public:
    static Help *instance();
    void setCommands(Commands *c);

    // command: whose shortcut to mention. page: a manual page, e.g. "effects".
    static void describe(QWidget *w, const QString &title, const QString &text,
                         const QString &command = {}, const QString &page = {});
    static QString tooltipHtml(const QString &title, const QString &text, const QString &keys);
    static bool hasHelp(const QWidget *w);

    struct Topic { QString title, text, keys, page; };
    // Help for a widget, or for the nearest parent that has some.
    static Topic topicFor(const QWidget *w);

signals:
    // The mouse moved onto something with an explanation (or, if the title is
    // empty, onto something without).
    void hovered(const Help::Topic &topic);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    Help();
    static void refresh(QWidget *w);
};
