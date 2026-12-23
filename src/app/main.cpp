#include "main_window.h"
#include "theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QSettings>
#include <QTimer>

int main(int argc, char **argv)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QApplication::setOrganizationName("LavenderTracker");
    QApplication::setApplicationName("LavenderTracker");
    QApplication::setApplicationDisplayName({});
    QApplication::setApplicationVersion(LAVENDER_VERSION);
    QApplication::setDesktopFileName("lavendertracker");

    QCommandLineParser args;
    args.setApplicationDescription("A friendly music tracker.");
    args.addHelpOption();
    args.addVersionOption();
    args.addPositionalArgument("song", "A song to open (.lavender, .it, .xm, .s3m or .mod).", "[song]");
    args.process(app);

    Theme::apply(QSettings().value("darkTheme", true).toBool());
    MainWindow window;
    window.show();
    const QString file = args.positionalArguments().value(0);
    QTimer::singleShot(0, &window, [&] { window.begin(file); });
    return QApplication::exec();
}
