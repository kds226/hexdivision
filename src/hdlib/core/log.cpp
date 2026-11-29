#include "core/log.h"

#include <QDateTime>
#include <QMutexLocker>
#include <QTextStream>

Log::Log(LogLevel level) : m_level(level) {}

Log::~Log() {
    QMutexLocker locker(&m_mutex);
    if (m_file.isOpen()) {
        m_file.close();
    }
}

void Log::setLevel(LogLevel level) {
    QMutexLocker locker(&m_mutex);
    m_level = level;
}

LogLevel Log::level() const {
    QMutexLocker locker(&m_mutex);
    return m_level;
}

bool Log::setFile(const QString &path) {
    QMutexLocker locker(&m_mutex);
    if (m_file.isOpen()) {
        m_file.close();
    }
    if (path.isEmpty()) {
        return true;
    }
    m_file.setFileName(path);
    return m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

void Log::setSink(Sink sink) {
    QMutexLocker locker(&m_mutex);
    m_sink = std::move(sink);
}

void Log::write(LogLevel level, const QString &module, const QString &message) {
    QMutexLocker locker(&m_mutex);
    if (static_cast<int>(level) < static_cast<int>(m_level)) {
        return;
    }

    if (m_sink) {
        m_sink(level, module, message);
        return;
    }

    const QString line = format(level, module, message) + QLatin1Char('\n');

    if (m_file.isOpen()) {
        m_file.write(line.toUtf8());
        m_file.flush();
        return;
    }

    QTextStream err(stderr);
    err << line;
    err.flush();
}

void Log::debug(const QString &module, const QString &message) {
    write(LogLevel::Debug, module, message);
}

void Log::info(const QString &module, const QString &message) {
    write(LogLevel::Info, module, message);
}

void Log::warn(const QString &module, const QString &message) {
    write(LogLevel::Warn, module, message);
}

void Log::error(const QString &module, const QString &message) {
    write(LogLevel::Error, module, message);
}

QString Log::levelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug:
        return QStringLiteral("DEBUG");
    case LogLevel::Info:
        return QStringLiteral("INFO");
    case LogLevel::Warn:
        return QStringLiteral("WARN");
    case LogLevel::Error:
        return QStringLiteral("ERROR");
    }
    return QStringLiteral("INFO");
}

QString Log::format(LogLevel level, const QString &module, const QString &message) {
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz"));
    return QStringLiteral("%1 %2 [%3] %4").arg(stamp, levelName(level), module, message);
}
