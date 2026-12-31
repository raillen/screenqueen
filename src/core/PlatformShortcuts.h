#pragma once

#include "core/NiriConfiguration.h"

#include <QString>
#include <QStringList>

struct PlatformShortcutResult {
    bool success = false;
    bool manual = false;
    QString message;
    QString backupPath;
};

// Atalhos globais para ambientes além do niri. O caminho do niri continua
// sendo tratado por ShortcutInstaller/NiriConfiguration sem alterações.
class PlatformShortcuts {
public:
    static QString markerStart();
    static QString markerEnd();

    static QString shortcutArguments(const QString& bindingKey);
    static QString swayKeyChord(const QString& niriShortcut);
    static QString hyprlandBindLine(const QString& niriShortcut, const QString& executablePath, const QString& bindingKey);
    static QString gnomeAccelerator(const QString& niriShortcut);

    static QString swayBlock(const ShortcutBindings& bindings, const QString& executablePath);
    static QString hyprlandBlock(const ShortcutBindings& bindings, const QString& executablePath);

    static bool applyBlockToText(QString& text, const QString& block, QString* errorMessage = nullptr);
    static bool removeBlockFromText(QString& text, QString* errorMessage = nullptr);

    static QString swayConfigPath(const QString& configHomeOverride = QString());
    static QString hyprlandConfigPath(const QString& configHomeOverride = QString());

    static QStringList gnomeCustomBindingPaths();
    static QList<QPair<QString, QPair<QString, QString>>> gnomeKeybindings(const ShortcutBindings& bindings,
                                                                          const QString& executablePath);

    static PlatformShortcutResult install(const ShortcutBindings& bindings, const QString& executablePath,
                                          const QString& configHomeOverride = QString());
    static PlatformShortcutResult remove(const QString& configHomeOverride = QString());

    static QString manualInstructions();

private:
    static PlatformShortcutResult installConfigBlock(bool sway, const ShortcutBindings& bindings,
                                                     const QString& executablePath, const QString& configHomeOverride);
    static PlatformShortcutResult removeConfigBlock(bool sway, const QString& configHomeOverride);
    static PlatformShortcutResult installGnome(const ShortcutBindings& bindings, const QString& executablePath);
    static PlatformShortcutResult removeGnome();
    static bool writeWithBackup(const QString& path, const QString& content, QString* backupPath, QString* errorMessage);
};
