#pragma once

#include <QImage>
#include <QString>

class DesktopIntegration {
public:
    static QString autostartFilePath();
    static QString buildAutostartEntry(const QString& executablePath);

    static bool setAutostartEnabled(bool enabled, const QString& executablePath, QString* errorMessage = nullptr);

    static bool copyImageToClipboard(const QImage& image, QString* errorMessage = nullptr);
    static void notify(const QString& title, const QString& message);
};
