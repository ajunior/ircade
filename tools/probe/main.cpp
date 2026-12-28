// Headless connectivity probe: connect, register, optionally join a channel,
// and print everything as it happens. Exercises the full ircade-core stack
// (TLS, CAP/SASL, state tracking) without any UI.
//
//   ircade-probe irc.libera.chat --join '#ircade-test' --verbose

#include "client.h"
#include "userlistmodel.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTimer>

#include <cstdio>

using namespace ircade;

static void printLine(const QString &bufferName, const Buffer::Line &line)
{
    QString out;
    if (line.kind == QLatin1String("message") || line.kind == QLatin1String("self"))
        out = QStringLiteral("[%1] <%2%3> %4").arg(line.time, line.prefix, line.nick, line.text);
    else if (line.kind == QLatin1String("action"))
        out = QStringLiteral("[%1] * %2 %3").arg(line.time, line.nick, line.text);
    else
        out = QStringLiteral("[%1] -- %2 %3").arg(line.time, line.nick, line.text);
    // Terminal escape safety (security.md §2): strip control chars before stdout.
    QString safe;
    for (const QChar c : std::as_const(out))
        if (c == u'\t' || c.unicode() >= 0x20)
            safe += c;
    std::printf("%-12s %s\n", qPrintable(bufferName.left(12)), qPrintable(safe));
    std::fflush(stdout);
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ircade-probe"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("host"), QStringLiteral("IRC server host"));
    parser.addOption({QStringLiteral("port"), QStringLiteral("Port (default 6697)"),
                      QStringLiteral("port"), QStringLiteral("6697")});
    parser.addOption({QStringLiteral("nick"), QStringLiteral("Nickname"),
                      QStringLiteral("nick"), QStringLiteral("ircade-probe")});
    parser.addOption({QStringLiteral("join"), QStringLiteral("Channel to join"),
                      QStringLiteral("channel")});
    parser.addOption({QStringLiteral("insecure"),
                      QStringLiteral("Plaintext connection (explicit opt-out of TLS)")});
    parser.addOption({QStringLiteral("sasl-user"), QStringLiteral("SASL username"),
                      QStringLiteral("user")});
    parser.addOption({QStringLiteral("sasl-pass"), QStringLiteral("SASL password"),
                      QStringLiteral("pass")});
    parser.addOption({{QStringLiteral("v"), QStringLiteral("verbose")},
                      QStringLiteral("Print raw protocol lines")});
    parser.addOption({QStringLiteral("quit-after"),
                      QStringLiteral("Disconnect after N seconds"), QStringLiteral("seconds")});
    parser.process(app);

    if (parser.positionalArguments().isEmpty())
        parser.showHelp(2);

    Network::Config cfg;
    cfg.connection.host = parser.positionalArguments().first();
    cfg.connection.port = quint16(parser.value(QStringLiteral("port")).toUInt());
    cfg.connection.tls = !parser.isSet(QStringLiteral("insecure"));
    cfg.connection.nick = parser.value(QStringLiteral("nick"));
    cfg.connection.altNick = cfg.connection.nick + QStringLiteral("_");
    cfg.connection.saslUser = parser.value(QStringLiteral("sasl-user"));
    cfg.connection.saslPassword = parser.value(QStringLiteral("sasl-pass"));
    cfg.connection.autoReconnect = false;
    if (parser.isSet(QStringLiteral("join")))
        cfg.autojoin = {parser.value(QStringLiteral("join"))};

    Client client;
    Network *network = client.addNetwork(cfg);

    const auto hookBuffer = [](Buffer *buffer) {
        QObject::connect(buffer, &Buffer::lineAppended,
                         [buffer](const Buffer::Line &line) { printLine(buffer->name(), line); });
    };
    hookBuffer(network->serverBuffer());
    QObject::connect(network, &Network::bufferAdded, hookBuffer);

    if (parser.isSet(QStringLiteral("v"))) {
        QObject::connect(network, &Network::rawLine, [](bool out, const QByteArray &line) {
            std::fprintf(stderr, "%s %s\n", out ? ">>" : "<<", line.constData());
        });
    }
    QObject::connect(network, &Network::connectionStateChanged, [network] {
        std::fprintf(stderr, "** connection state: %s\n",
                     network->isConnected() ? "ready" : "not ready");
    });

    if (parser.isSet(QStringLiteral("quit-after"))) {
        const int secs = parser.value(QStringLiteral("quit-after")).toInt();
        QTimer::singleShot(secs * 1000, [network, &app] {
            network->disconnectFromServer(QStringLiteral("probe done"));
            QTimer::singleShot(1500, &app, &QCoreApplication::quit);
        });
    }

    network->connectToServer();
    return app.exec();
}
