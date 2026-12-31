#pragma once

#include <QDateTime>
#include <QDir>
#include <QString>

namespace FileNaming {

QString expandUserPath(const QString& path);
QString defaultSaveDirectory();
QString resolveSaveDirectory(const QString& rawDirectory);

QString sanitizeBaseName(const QString& name);
QString formatTimestampedName(const QString& pattern, const QDateTime& moment);
QString extensionForFormat(const QString& format);
QString ensureFileExtension(const QString& path, const QString& format);
QString uniqueFilePath(const QDir& directory, const QString& baseName, const QString& extension);
QString suggestedFilePath(const QString& saveDirectory, const QString& fileNamePattern,
                         const QString& imageFormat, const QDateTime& moment = QDateTime::currentDateTime());

QString imageFormatFromExtension(const QString& extension);
QString fileDialogFilterForFormat(const QString& format);

} // namespace FileNaming
