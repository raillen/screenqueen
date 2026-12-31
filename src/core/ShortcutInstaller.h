#pragma once

#include "core/NiriConfiguration.h"

#include <QString>
#include <QStringList>

struct ShortcutInstallResult {
    bool success = false;
    QString message;
    QString backupPath;
    QStringList conflicts;
};

class ShortcutInstaller {
public:
    static ShortcutInstallResult install(const ShortcutBindings& bindings, const QString& executablePath,
                                         const QString& configurationPath = QString());
    static ShortcutInstallResult remove(const QString& configurationPath = QString());

    static ShortcutInstallResult installSystemDefault(const QString& executablePath,
                                                      const QString& configurationPath = QString());
    static ShortcutInstallResult removeSystemDefault(const QString& configurationPath = QString());
    static bool isSystemDefaultInstalled(const QString& configurationPath = QString(), QString* errorMessage = nullptr);

private:
    static QString resolvedConfigurationPath(const QString& configurationPath);
    static QString backupConfiguration(const QString& configurationPath, QString* errorMessage);
    static bool writeConfiguration(const QString& configurationPath, const QString& content, QString* errorMessage);
    static bool reloadNiri(QString* errorMessage);
    static bool restoreBackup(const QString& configurationPath, const QString& backupPath);
};
