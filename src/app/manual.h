// The manual. Its pages are Markdown files in resources/manual, with a few
// additions:
//
//   {key:play-song}      the current shortcut of a command
//   {note:C-5} {ins:01} {vol:v64} {fx:D04}    text in the pattern's colours
//   [text](effects)      a link to another page; (effects#speed) to a heading
//   {{shortcuts}}        parts generated from the program itself, so that the
//   {{effects}} ...      manual can never disagree with it
#pragma once

#include <QDialog>
#include <QMap>
#include <QString>
#include <vector>

class Commands;
class QLineEdit;
class QListWidget;
class QTextBrowser;

struct ManualPage { QString id, title; };

class Manual {
public:
    static const std::vector<ManualPage> &pages();
    static QString title(const QString &id);
    static QString source(const QString &id);  // Markdown, with the {...} marks
    static QString html(const QString &id, const Commands &commands);
    static QString plainText(const QString &id, const Commands &commands);
    // The whole manual as one web page, for reading outside the program.
    static QString standalone(const Commands &commands);
    // Problems such as links to missing pages or commands; used by the tests.
    static QStringList check(const Commands &commands);

private:
    static QString expand(const QString &markdown, const Commands &commands);
    static QString toHtml(const QString &markdown);
};

class ManualWindow : public QDialog {
    Q_OBJECT
public:
    explicit ManualWindow(Commands *commands, QWidget *parent = nullptr);
    void openPage(const QString &link);        // "effects" or "effects#anchor"

private:
    void search(const QString &text);
    void render();
    Commands *m_commands;
    QListWidget *m_contents;
    QLineEdit *m_search;
    QTextBrowser *m_view;
    QString m_page;
    std::vector<QString> m_history;
};
