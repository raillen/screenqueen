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
    // install/remove roteiam automaticamente para o DE detectado. Os métodos installInNiri/
    // removeInNiri (e installSystemDefault) mantêm o comportamento do niri puro para testes e CLI.
    static ShortcutInstallResult install(const ShortcutBindings& bindings, const QString& executablePath,
                                         const QString& configurationPath = QString());
    static ShortcutInstallResult remove(const QString& configurationPath = QString());
    static ShortcutInstallResult installInNiri(const ShortcutBindings& bindings, const QString& executablePath,
                                               const QString& configurationPath = QString());
    static ShortcutInstallResult removeInNiri(const QString& configurationPath = QString());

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
