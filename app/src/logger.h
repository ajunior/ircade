#pragma once

#include "network.h"

#include <QFile>
#include <QHash>
#include <QObject>

namespace ircade {

// Opt-in plain-text chat logs, one file per buffer under
// <data>/logs/<network>/<buffer>.log. Files and directories are created
// owner-only; formatting codes are stripped before writing (security.md §5).
class Logger : public QObject
{
    Q_OBJECT

public:
    explicit Logger(const QString &baseDir = {}, QObject *parent = nullptr);
    ~Logger() override;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    void attach(Network *network); // hooks current and future buffers

private:
    void hookBuffer(Network *network, Buffer *buffer);
    void write(const QString &networkName, const QString &bufferName, const Buffer::Line &line);
    static QString sanitizeFileName(const QString &name);

    QString m_baseDir;
    bool m_enabled = false;
    QHash<QString, QFile *> m_files; // path -> open append handle
};

} // namespace ircade
