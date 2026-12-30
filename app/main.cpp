#include "appcontroller.h"
#include "dccchat.h"
#include "dccmanager.h"
#include "dcctransfer.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>

namespace {

QString bundledTranslationsDir()
{
    const QString appDir = QCoreApplication::applicationDirPath();
#if defined(Q_OS_MACOS)
    return appDir + QStringLiteral("/../Resources/translations");
#else
    return appDir + QStringLiteral("/../share/ircade/translations");
#endif
}

void installTranslation(QCoreApplication &app)
{
    auto *translator = new QTranslator(&app);
    QStringList dirs;
#ifdef IRCADE_BUILD_TRANSLATIONS
    dirs.append(QStringLiteral(IRCADE_BUILD_TRANSLATIONS));
#endif
    dirs.append(bundledTranslationsDir());
#ifdef IRCADE_INSTALL_TRANSLATIONS
    dirs.append(QStringLiteral(IRCADE_INSTALL_TRANSLATIONS));
#endif
    dirs.append(QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                          QStringLiteral("ircade/translations"),
                                          QStandardPaths::LocateDirectory));
    for (const QString &dir : std::as_const(dirs)) {
        if (translator->load(QLocale::system(), QStringLiteral("ircade"),
                             QStringLiteral("_"), dir)) {
            app.installTranslator(translator);
            return;
        }
    }
    delete translator;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // Single-name convention: config lands in ~/.config/ircade, data in
    // ~/.local/share/ircade (an org name would nest a second directory level).
    app.setApplicationName(QStringLiteral("ircade"));
#ifdef IRCADE_VERSION
    app.setApplicationVersion(QStringLiteral(IRCADE_VERSION));
#endif
    app.setWindowIcon(QIcon(QStringLiteral(":/ircade/ircade-128.png")));
    installTranslation(app);

    // Mahina bundles its UI/mono/icon fonts as Qt resources.
    const char *fonts[] = {
        "InterVariable.ttf",     "JetBrainsMonoVariable.ttf", "Phosphor-Regular.ttf",
        "Phosphor-Thin.ttf",     "Phosphor-Light.ttf",        "Phosphor-Bold.ttf",
        "Phosphor-Fill.ttf",     "Phosphor-Duotone.ttf",
    };
    for (const char *font : fonts)
        QFontDatabase::addApplicationFont(QStringLiteral(":/qt/qml/Mahina/assets/fonts/%1")
                                              .arg(QLatin1String(font)));

    qmlRegisterType<ircade::AppController>("Ircade", 1, 0, "AppController");
    // Referenced from QML for their enums/roles but never constructed there.
    qmlRegisterUncreatableType<ircade::DccManager>(
        "Ircade", 1, 0, "DccManager", QStringLiteral("owned by AppController"));
    qmlRegisterUncreatableType<ircade::DccTransfer>(
        "Ircade", 1, 0, "DccTransfer", QStringLiteral("created by DccManager"));
    qmlRegisterUncreatableType<ircade::DccChat>(
        "Ircade", 1, 0, "DccChat", QStringLiteral("created by AppController"));

    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qt/qml"));

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Ircade/Main.qml")));

    if (qEnvironmentVariableIsSet("IRCADE_SMOKE_EXIT"))
        QTimer::singleShot(250, &app, &QCoreApplication::quit);

    return app.exec();
}
