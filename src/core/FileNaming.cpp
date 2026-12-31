#include "core/FileNaming.h"
#include "core/I18n.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

#include <ctime>
#include <vector>

namespace FileNaming {

QString expandUserPath(const QString& path)
{
    QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }
    if (trimmed == QStringLiteral("~")) {
        return QDir::homePath();
    }
    if (trimmed.startsWith(QStringLiteral("~/")) || trimmed.startsWith(QStringLiteral("~\\"))) {
        trimmed = QDir::homePath() + trimmed.mid(1);
    }
    return QDir::cleanPath(trimmed);
}

QString defaultSaveDirectory()
{
    QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pictures.isEmpty()) {
        pictures = QDir::homePath() + QStringLiteral("/Pictures");
    }
    return QDir::cleanPath(pictures + QStringLiteral("/Screenshots"));
}

QString sanitizeBaseName(const QString& name)
{
    QString clean = name;
    clean.replace(QLatin1Char('/'), QLatin1Char('-'));
    clean.replace(QLatin1Char('\\'), QLatin1Char('-'));
    clean.replace(QStringLiteral("\r"), QString());
    clean.replace(QStringLiteral("\n"), QString());
    clean.replace(QStringLiteral("\t"), QStringLiteral(" "));
    clean = clean.trimmed();
    while (clean.endsWith(QLatin1Char('.'))) {
        clean.chop(1);
    }
    if (clean.isEmpty() || clean == QStringLiteral(".") || clean == QStringLiteral("..")) {
        clean = QStringLiteral("ScreenQueen");
    }
    return clean;
}

QString formatTimestampedName(const QString& pattern, const QDateTime& moment)
{
    const QDateTime localMoment = moment.toLocalTime();
    const std::time_t seconds = localMoment.toSecsSinceEpoch();
    std::tm timeInfo {};
#if defined(Q_OS_WIN)
    localtime_s(&timeInfo, &seconds);
#else
    localtime_r(&seconds, &timeInfo);
#endif

    const QByteArray patternBytes = pattern.toUtf8();
    std::size_t bufferSize = static_cast<std::size_t>(patternBytes.size()) * 4 + 256;
    if (bufferSize < 512) {
        bufferSize = 512;
    }

    for (int attempt = 0; attempt < 4; ++attempt) {
        std::vector<char> buffer(bufferSize);
        const std::size_t written = std::strftime(buffer.data(), buffer.size(), patternBytes.constData(), &timeInfo);
        if (written > 0) {
            const QString formatted = QString::fromUtf8(buffer.data(), static_cast<int>(written));
            return sanitizeBaseName(formatted);
        }
        if (patternBytes.isEmpty()) {
            break;
        }
        bufferSize *= 2;
    }

    return QStringLiteral("ScreenQueen");
}

QString extensionForFormat(const QString& format)
{
    const QString normalized = format.trimmed().toLower();
    if (normalized == QStringLiteral("jpeg") || normalized == QStringLiteral("jpg")) {
        return QStringLiteral("jpg");
    }
    if (normalized == QStringLiteral("webp")) {
        return QStringLiteral("webp");
    }
    return QStringLiteral("png");
}

QString ensureFileExtension(const QString& path, const QString& format)
{
    if (path.isEmpty()) {
        return path;
    }
    const QString extension = extensionForFormat(format);
    const QString suffix = QFileInfo(path).suffix();
    if (suffix.isEmpty()) {
        return path + QLatin1Char('.') + extension;
    }
    return path;
}

QString uniqueFilePath(const QDir& directory, const QString& baseName, const QString& extension)
{
    const QString cleanBase = sanitizeBaseName(baseName);
    const QString cleanExtension = extension.startsWith(QLatin1Char('.')) ? extension.mid(1) : extension;

    QString candidate = directory.filePath(cleanBase + QLatin1Char('.') + cleanExtension);
    if (!QFileInfo::exists(candidate)) {
        return candidate;
    }

    for (int index = 2; index < 10000; ++index) {
        candidate = directory.filePath(QStringLiteral("%1 (%2).%3").arg(cleanBase).arg(index).arg(cleanExtension));
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }

    return directory.filePath(cleanBase + QLatin1Char('.') + cleanExtension);
}

QString resolveSaveDirectory(const QString& rawDirectory)
{
    QString resolved = expandUserPath(rawDirectory);
    if (resolved.isEmpty()) {
        resolved = defaultSaveDirectory();
    }
    if (!QDir::isAbsolutePath(resolved)) {
        resolved = QDir::cleanPath(QDir::homePath() + QLatin1Char('/') + resolved);
    }
    return resolved;
}

QString suggestedFilePath(const QString& saveDirectory, const QString& fileNamePattern,
                          const QString& imageFormat, const QDateTime& moment)
{
    const QString directory = resolveSaveDirectory(saveDirectory);
    const QString base = formatTimestampedName(fileNamePattern, moment);
    const QString extension = extensionForFormat(imageFormat);
    QString baseWithoutExtension = base;
    if (baseWithoutExtension.endsWith(QLatin1Char('.') + extension, Qt::CaseInsensitive)) {
        baseWithoutExtension.chop(extension.size() + 1);
    }
    return uniqueFilePath(QDir(directory), baseWithoutExtension, extension);
}

QString imageFormatFromExtension(const QString& extension)
{
    const QString lower = extension.trimmed().toLower();
    if (lower == QStringLiteral("png")) {
        return QStringLiteral("png");
    }
    if (lower == QStringLiteral("jpg") || lower == QStringLiteral("jpeg")) {
        return QStringLiteral("jpeg");
    }
    if (lower == QStringLiteral("webp")) {
        return QStringLiteral("webp");
    }
    return QString();
}

QString fileDialogFilterForFormat(const QString& format)
{
    const QString normalized = format.trimmed().toLower();
    if (normalized == QStringLiteral("jpeg") || normalized == QStringLiteral("jpg")) {
        return I18n::text("msg.filterJpeg");
    }
    if (normalized == QStringLiteral("webp")) {
        return I18n::text("msg.filterWebp");
    }
    return I18n::text("msg.filterPng");
}

} // namespace FileNaming
