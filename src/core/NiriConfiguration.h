#pragma once

#include <QString>
#include <QStringList>

#include <optional>

struct ShortcutBindings {
    QString region;
    QString window;
    QString monitor;
    QString full;
    QString open;
    QString freeze;

    QStringList all() const;
};

struct ScreenshotPathSetting {
    bool found = false;
    bool enabled = false;
    QString path;
};

class NiriConfiguration {
public:
    static QString configFilePath();

    static ScreenshotPathSetting parseScreenshotPathFromText(const QString& configText);
    static ScreenshotPathSetting readScreenshotPathSetting();

    static bool validateShortcut(const QString& shortcut);
    static QStringList validateShortcutBindings(const ShortcutBindings& bindings);
    static QStringList findBindConflicts(const QString& configText, const ShortcutBindings& bindings);

    static QString buildShortcutBlock(const ShortcutBindings& bindings, const QString& executablePath);
    static bool applyShortcutBlock(QString& configText, const QString& block, QString* errorMessage = nullptr);
    static bool removeShortcutBlock(QString& configText, QString* errorMessage = nullptr);
    static bool hasShortcutBlock(const QString& configText);
    static bool isShortcutBlockInsideBinds(const QString& configText);

    static QString buildSystemDefaultBlock(const QString& executablePath);
    static bool hasSystemDefaultBlock(const QString& configText);
    static bool commentNiriScreenshotBinds(QString& configText, QStringList* conflicts, QString* errorMessage = nullptr);
    static bool restoreNiriScreenshotBinds(QString& configText, bool* changed = nullptr);
    static bool applySystemDefaultBlock(QString& configText, const QString& block, QString* errorMessage = nullptr);
    static bool removeSystemDefaultBlock(QString& configText, QString* errorMessage = nullptr);

    static QString quoteKdlString(const QString& value);

    static QString markerStart();
    static QString markerEnd();
    static QString systemMarkerStart();
    static QString systemMarkerEnd();
    static QString disabledScreenshotPrefix();
};
