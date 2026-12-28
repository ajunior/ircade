#include "logger.h"

#include "textutil.h"

#include <QDateTime>
#include <QDir>
#include <QStandardPaths>

namespace ircade {

Logger::Logger(const QString &baseDir, QObject *parent) : QObject(parent), m_baseDir(baseDir)
{
    if (m_baseDir.isEmpty())
        m_baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + QStringLiteral("/logs");
}

Logger::~Logger()
{
    qDeleteAll(m_files);
}

void Logger::setEnabled(bool enabled)
{
    m_enabled = enabled;
    if (!enabled) {
        qDeleteAll(m_files); // close handles; nothing else touches them
        m_files.clear();
    }
}

void Logger::attach(Network *network)
{
    for (Buffer *buffer : network->buffers())
        hookBuffer(network, buffer);
    connect(network, &Network::bufferAdded, this,
            [this, network](Buffer *buffer) { hookBuffer(network, buffer); });
}

void Logger::hookBuffer(Network *network, Buffer *buffer)
{
    connect(buffer, &Buffer::lineAppended, this,
            [this, network, buffer](const Buffer::Line &line) {
                if (m_enabled)
                    write(network->name(), buffer->name(), line);
            });
}

QString Logger::sanitizeFileName(const QString &name)
{
    // Buffer names come from the network — never let them traverse paths.
    QString out;
    for (const QChar c : name) {
        if (c.isLetterOrNumber() || QStringLiteral("#&+-._[]{}^`|").contains(c))
            out += c;
        else
            out += u'_';
    }
    if (out.isEmpty() || out.startsWith(u'.'))
        out.prepend(u'_');
    return out.left(80);
}

void Logger::write(const QString &networkName, const QString &bufferName,
                   const Buffer::Line &line)
{
    const QString dir = m_baseDir + u'/' + sanitizeFileName(networkName);
    const QString path = dir + u'/' + sanitizeFileName(bufferName) + QStringLiteral(".log");

    QFile *file = m_files.value(path);
    if (!file) {
        QDir().mkpath(dir);
        QFile::setPermissions(m_baseDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        file = new QFile(path);
        if (!file->open(QIODevice::Append | QIODevice::Text)) {
            delete file;
            return;
        }
        file->setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        m_files.insert(path, file);
    }

    const QString stamp =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
    QString entry;
    if (line.kind == QLatin1String("message") || line.kind == QLatin1String("self"))
        entry = QStringLiteral("[%1] <%2%3> %4").arg(stamp, line.prefix, line.nick, line.text);
    else if (line.kind == QLatin1String("action"))
        entry = QStringLiteral("[%1] * %2 %3").arg(stamp, line.nick, line.text);
    else
        entry = QStringLiteral("[%1] -- %2 %3").arg(stamp, line.nick, line.text);

    file->write(stripFormatting(entry).toUtf8() + '\n');
    file->flush();
}

} // namespace ircade
