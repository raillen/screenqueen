#include "core/PlatformShortcuts.h"

#include "core/DesktopEnvironment.h"
#include "core/I18n.h"
#include "core/ProcessRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString configHome(const QString& overridePath)
{
    if (!overridePath.isEmpty()) {
        return overridePath;
    }
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!xdg.isEmpty()) {
        return xdg;
    }
    return QDir::homePath() + QStringLiteral("/.config");
}

struct BindingEntry {
    QString binding;
    QString arguments;
    QString commandKey;
};

QList<BindingEntry> bindingEntries(const ShortcutBindings& bindings)
{
    return {
        {bindings.region.trimmed(), PlatformShortcuts::shortcutArguments(QStringLiteral("region")), QStringLiteral("region")},
        {bindings.window.trimmed(), PlatformShortcuts::shortcutArguments(QStringLiteral("window")), QStringLiteral("window")},
        {bindings.monitor.trimmed(), PlatformShortcuts::shortcutArguments(QStringLiteral("monitor")), QStringLiteral("monitor")},
        {bindings.full.trimmed(), PlatformShortcuts::shortcutArguments(QStringLiteral("full")), QStringLiteral("full")},
        {bindings.open.trimmed(), PlatformShortcuts::shortcutArguments(QStringLiteral("open")), QStringLiteral("open")},
        {bindings.freeze.trimmed(), PlatformShortcuts::shortcutArguments(QStringLiteral("freeze")), QStringLiteral("freeze")},
    };
}

QString shellQuoted(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString commandLine(const QString& executablePath, const QString& arguments)
{
    return shellQuoted(executablePath) + (arguments.isEmpty() ? QString() : QLatin1Char(' ') + arguments);
}

} // namespace

QString PlatformShortcuts::markerStart()
{
    return QStringLiteral("# >>> screenqueen shortcuts >>>");
}

QString PlatformShortcuts::markerEnd()
{
    return QStringLiteral("# <<< screenqueen shortcuts <<<");
}

QString PlatformShortcuts::shortcutArguments(const QString& bindingKey)
{
    if (bindingKey == QStringLiteral("open")) {
        return QStringLiteral("window");
    }
    if (bindingKey == QStringLiteral("freeze")) {
        return QStringLiteral("capture --mode freeze");
    }
    if (bindingKey == QStringLiteral("full")) {
        return QStringLiteral("capture --mode full");
    }
    if (bindingKey == QStringLiteral("monitor")) {
        return QStringLiteral("capture --mode monitor");
    }
    if (bindingKey == QStringLiteral("window")) {
        return QStringLiteral("capture --mode window");
    }
    if (bindingKey == QStringLiteral("region")) {
        return QStringLiteral("capture --mode region");
    }
    return QString();
}

QString PlatformShortcuts::swayKeyChord(const QString& niriShortcut)
{
    const QString trimmed = niriShortcut.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }
    QStringList parts = trimmed.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    for (QString& part : parts) {
        const QString lower = part.trimmed().toLower();
        if (lower == QStringLiteral("mod")) {
            part = QStringLiteral("$mod");
        } else if (lower == QStringLiteral("super") || lower == QStringLiteral("meta") || lower == QStringLiteral("win")) {
            part = QStringLiteral("Mod4");
        } else if (lower == QStringLiteral("ctrl") || lower == QStringLiteral("control")) {
            part = QStringLiteral("Ctrl");
        } else if (lower == QStringLiteral("shift")) {
            part = QStringLiteral("Shift");
        } else if (lower == QStringLiteral("alt")) {
            part = QStringLiteral("Alt");
        } else {
            part = part.trimmed();
        }
    }
    return parts.join(QLatin1Char('+'));
}

QString PlatformShortcuts::hyprlandBindLine(const QString& niriShortcut, const QString& executablePath, const QString& bindingKey)
{
    const QString trimmed = niriShortcut.trimmed();
    if (trimmed.trimmed().isEmpty()) {
        return QString();
    }
    const QStringList parts = trimmed.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    QStringList modifiers;
    QString key;
    for (const QString& raw : parts) {
        const QString lower = raw.trimmed().toLower();
        if (lower == QStringLiteral("mod") || lower == QStringLiteral("super") || lower == QStringLiteral("meta") || lower == QStringLiteral("win")) {
            modifiers.append(QStringLiteral("SUPER"));
        } else if (lower == QStringLiteral("ctrl") || lower == QStringLiteral("control")) {
            modifiers.append(QStringLiteral("CTRL"));
        } else if (lower == QStringLiteral("shift")) {
            modifiers.append(QStringLiteral("SHIFT"));
        } else if (lower == QStringLiteral("alt")) {
            modifiers.append(QStringLiteral("ALT"));
        } else {
            key = raw.trimmed();
        }
    }
    const QString arguments = shortcutArguments(bindingKey);
    const QString command = executablePath + (arguments.isEmpty() ? QString() : QLatin1Char(' ') + arguments);
    return QStringLiteral("bind = %1, %2, exec, %3").arg(modifiers.join(QLatin1Char(' ')), key, command);
}

QString PlatformShortcuts::gnomeAccelerator(const QString& niriShortcut)
{
    const QStringList parts = niriShortcut.trimmed().split(QLatin1Char('+'), Qt::SkipEmptyParts);
    QString accelerator;
    QString key;
    for (const QString& raw : parts) {
        const QString lower = raw.trimmed().toLower();
        if (lower == QStringLiteral("mod") || lower == QStringLiteral("super") || lower == QStringLiteral("meta") || lower == QStringLiteral("win")) {
            accelerator += QStringLiteral("<Super>");
        } else if (lower == QStringLiteral("ctrl") || lower == QStringLiteral("control")) {
            accelerator += QStringLiteral("<Control>");
        } else if (lower == QStringLiteral("shift")) {
            accelerator += QStringLiteral("<Shift>");
        } else if (lower == QStringLiteral("alt")) {
            accelerator += QStringLiteral("<Alt>");
        } else {
            key = raw.trimmed();
        }
    }
    if (key.size() == 1) {
        key = key.toLower();
    }
    return accelerator + key;
}

QString PlatformShortcuts::swayBlock(const ShortcutBindings& bindings, const QString& executablePath)
{
    QString block;
    block += markerStart() + QLatin1Char('\n');
    block += QStringLiteral("# Gerado pelo ScreenQueen. Este bloco pode ser removido pela interface do app.\n");
    for (const BindingEntry& entry : bindingEntries(bindings)) {
        if (entry.binding.isEmpty()) {
            continue;
        }
        const QString chord = swayKeyChord(entry.binding);
        if (chord.isEmpty()) {
            continue;
        }
        block += QStringLiteral("bindsym %1 exec %2\n").arg(chord, commandLine(executablePath, entry.arguments));
    }
    block += markerEnd() + QLatin1Char('\n');
    return block;
}

QString PlatformShortcuts::hyprlandBlock(const ShortcutBindings& bindings, const QString& executablePath)
{
    QString block;
    block += markerStart() + QLatin1Char('\n');
    block += QStringLiteral("# Gerado pelo ScreenQueen. Este bloco pode ser removido pela interface do app.\n");
    for (const BindingEntry& entry : bindingEntries(bindings)) {
        if (entry.binding.isEmpty()) {
            continue;
        }
        const QString line = hyprlandBindLine(entry.binding, executablePath, entry.commandKey);
        if (!line.isEmpty()) {
            block += line + QLatin1Char('\n');
        }
    }
    block += markerEnd() + QLatin1Char('\n');
    return block;
}

bool PlatformShortcuts::applyBlockToText(QString& text, const QString& block, QString* errorMessage)
{
    Q_UNUSED(errorMessage)
    const QString startMarker = markerStart();
    const QString endMarker = markerEnd();
    const int start = text.indexOf(startMarker);
    if (start >= 0) {
        const int end = text.indexOf(endMarker, start);
        if (end < 0) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Bloco de atalhos do ScreenQueen incompleto na configuração.");
            }
            return false;
        }
        int eraseEnd = end + endMarker.size();
        if (eraseEnd < text.size() && text.at(eraseEnd) == QLatin1Char('\n')) {
            ++eraseEnd;
        }
        text.remove(start, eraseEnd - start);
    }
    if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n'))) {
        text += QLatin1Char('\n');
    }
    if (!text.isEmpty()) {
        text += QLatin1Char('\n');
    }
    text += block;
    return true;
}

bool PlatformShortcuts::removeBlockFromText(QString& text, QString* errorMessage)
{
    const QString startMarker = markerStart();
    const QString endMarker = markerEnd();
    const int start = text.indexOf(startMarker);
    if (start < 0) {
        text.remove(QRegularExpression(QStringLiteral("\\n{3,}")));
        return true;
    }
    const int end = text.indexOf(endMarker, start);
    if (end < 0) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Bloco de atalhos do ScreenQueen incompleto na configuração.");
        }
        return false;
    }
    int eraseEnd = end + endMarker.size();
    if (eraseEnd < text.size() && text.at(eraseEnd) == QLatin1Char('\n')) {
        ++eraseEnd;
    }
    text.remove(start, eraseEnd - start);
    text.remove(QRegularExpression(QStringLiteral("\\n{3,}")));
    if (text.endsWith(QStringLiteral("\n\n"))) {
        text.chop(1);
    }
    return true;
}

QString PlatformShortcuts::swayConfigPath(const QString& configHomeOverride)
{
    return configHome(configHomeOverride) + QStringLiteral("/sway/config");
}

QString PlatformShortcuts::hyprlandConfigPath(const QString& configHomeOverride)
{
    return configHome(configHomeOverride) + QStringLiteral("/hypr/hyprland.conf");
}

QStringList PlatformShortcuts::gnomeCustomBindingPaths()
{
    return {
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-region/"),
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-window/"),
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-monitor/"),
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-full/"),
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-open/"),
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-freeze/"),
    };
}

QList<QPair<QString, QPair<QString, QString>>> PlatformShortcuts::gnomeKeybindings(const ShortcutBindings& bindings,
                                                                                   const QString& executablePath)
{
    QList<QPair<QString, QPair<QString, QString>>> result;
    for (const BindingEntry& entry : bindingEntries(bindings)) {
        if (entry.binding.isEmpty()) {
            continue;
        }
        const QString path = QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/screenqueen-%1/")
                                 .arg(entry.commandKey);
        const QString command = executablePath + (entry.arguments.isEmpty() ? QString() : QLatin1Char(' ') + entry.arguments);
        result.append({path, {gnomeAccelerator(entry.binding), command}});
    }
    return result;
}

PlatformShortcutResult PlatformShortcuts::install(const ShortcutBindings& bindings, const QString& executablePath,
                                                  const QString& configHomeOverride)
{
    switch (DesktopEnvironment::detectShortcutDesktop()) {
    case ShortcutDesktopKind::Sway:
        return installConfigBlock(true, bindings, executablePath, configHomeOverride);
    case ShortcutDesktopKind::Hyprland:
        return installConfigBlock(false, bindings, executablePath, configHomeOverride);
    case ShortcutDesktopKind::Gnome:
        return installGnome(bindings, executablePath);
    case ShortcutDesktopKind::Niri:
        break;
    case ShortcutDesktopKind::Unsupported:
        break;
    }
    PlatformShortcutResult result;
    result.manual = true;
    result.message = manualInstructions();
    return result;
}

PlatformShortcutResult PlatformShortcuts::remove(const QString& configHomeOverride)
{
    switch (DesktopEnvironment::detectShortcutDesktop()) {
    case ShortcutDesktopKind::Sway:
        return removeConfigBlock(true, configHomeOverride);
    case ShortcutDesktopKind::Hyprland:
        return removeConfigBlock(false, configHomeOverride);
    case ShortcutDesktopKind::Gnome:
        return removeGnome();
    case ShortcutDesktopKind::Niri:
    case ShortcutDesktopKind::Unsupported:
        break;
    }
    PlatformShortcutResult result;
    result.manual = true;
    result.message = manualInstructions();
    return result;
}

QString PlatformShortcuts::manualInstructions()
{
    return I18n::text("msg.shortcutManualInstructions");
}

PlatformShortcutResult PlatformShortcuts::installConfigBlock(bool sway, const ShortcutBindings& bindings,
                                                             const QString& executablePath,
                                                             const QString& configHomeOverride)
{
    PlatformShortcutResult result;
    const QString path = sway ? swayConfigPath(configHomeOverride) : hyprlandConfigPath(configHomeOverride);
    QFile file(path);
    if (!file.exists()) {
        result.message = I18n::text("msg.shortcutConfigNotFound").arg(path);
        return result;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        return result;
    }
    QString text = QString::fromUtf8(file.readAll());
    file.close();
    const QString block = sway ? swayBlock(bindings, executablePath) : hyprlandBlock(bindings, executablePath);
    QString error;
    if (!applyBlockToText(text, block, &error)) {
        result.message = error;
        return result;
    }
    QString backupPath;
    if (!writeWithBackup(path, text, &backupPath, &error)) {
        result.message = error;
        return result;
    }
    const QString cmd = sway ? QStringLiteral("swaymsg") : QStringLiteral("hyprctl");
    const ProcessResult reload = ProcessRunner::run(cmd, {QStringLiteral("reload")}, 5000);
    result.success = true;
    result.backupPath = backupPath;
    if (!reload.succeeded()) {
        result.message = I18n::text("msg.shortcutInstalledReloadFailed")
                             .arg(path, backupPath, QString::fromUtf8(reload.standardError).trimmed());
    } else {
        result.message = I18n::text("msg.shortcutInstalled").arg(path, backupPath);
    }
    return result;
}

PlatformShortcutResult PlatformShortcuts::removeConfigBlock(bool sway, const QString& configHomeOverride)
{
    PlatformShortcutResult result;
    const QString path = sway ? swayConfigPath(configHomeOverride) : hyprlandConfigPath(configHomeOverride);
    if (!QFile::exists(path)) {
        result.success = true;
        result.message = I18n::text("msg.shortcutAlreadyRemoved");
        return result;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        return result;
    }
    QString text = QString::fromUtf8(file.readAll());
    file.close();
    QString error;
    if (!removeBlockFromText(text, &error)) {
        result.message = error;
        return result;
    }
    QString backupPath;
    if (!writeWithBackup(path, text, &backupPath, &error)) {
        result.message = error;
        return result;
    }
    const ProcessResult reload = ProcessRunner::run(sway ? QStringLiteral("swaymsg") : QStringLiteral("hyprctl"),
                                                    {QStringLiteral("reload")}, 5000);
    result.success = true;
    result.backupPath = backupPath;
    result.message = reload.succeeded()
        ? I18n::text("msg.shortcutRemoved").arg(path, backupPath)
        : I18n::text("msg.shortcutInstalledReloadFailed").arg(path, backupPath, QString::fromUtf8(reload.standardError).trimmed());
    return result;
}

PlatformShortcutResult PlatformShortcuts::installGnome(const ShortcutBindings& bindings, const QString& executablePath)
{
    PlatformShortcutResult result;
    const QString gsettings = ProcessRunner::findExecutable(QStringLiteral("gsettings"));
    if (gsettings.isEmpty()) {
        result.manual = true;
        result.message = manualInstructions();
        return result;
    }
    const QString mediaKeysSchema = QStringLiteral("org.gnome.settings-daemon.plugins.media-keys");
    const ProcessResult current = ProcessRunner::run(gsettings, {QStringLiteral("get"), mediaKeysSchema, QStringLiteral("custom-keybindings")}, 5000);
    if (!current.succeeded()) {
        result.message = I18n::text("msg.shortcutBackendFailed").arg(QString::fromUtf8(current.standardError).trimmed());
        return result;
    }
    const QString rawList = QString::fromUtf8(current.standardOutput).trimmed();
    QStringList paths;
    QRegularExpression quoted(QStringLiteral("'([^']*)'"));
    auto it = quoted.globalMatch(rawList);
    while (it.hasNext()) {
        const QString value = it.next().captured(1);
        if (!value.contains(QStringLiteral("/screenqueen-"))) {
            paths.append(value);
        }
    }
    const auto keybindings = gnomeKeybindings(bindings, executablePath);
    for (const auto& entry : keybindings) {
        const QString schema = QStringLiteral("org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:%1").arg(entry.first);
        const QString name = QStringLiteral("ScreenQueen: %1").arg(entry.first.section(QLatin1Char('/'), -2, -2));
        if (!ProcessRunner::run(gsettings, {QStringLiteral("set"), schema, QStringLiteral("name"), name}, 5000).succeeded()
            || !ProcessRunner::run(gsettings, {QStringLiteral("set"), schema, QStringLiteral("command"), entry.second.second}, 5000).succeeded()
            || !ProcessRunner::run(gsettings, {QStringLiteral("set"), schema, QStringLiteral("binding"), entry.second.first}, 5000).succeeded()) {
            result.message = I18n::text("msg.shortcutBackendFailed").arg(QStringLiteral("gsettings"));
            return result;
        }
        paths.append(entry.first);
    }
    QStringList quotedPaths;
    for (const QString& p : paths) {
        quotedPaths.append(QLatin1Char('\'') + p + QLatin1Char('\''));
    }
    const QString listLiteral = QLatin1Char('[') + quotedPaths.join(QStringLiteral(", ")) + QLatin1Char(']');
    const ProcessResult setResult = ProcessRunner::run(gsettings, {QStringLiteral("set"), mediaKeysSchema, QStringLiteral("custom-keybindings"), listLiteral}, 5000);
    if (!setResult.succeeded()) {
        result.message = I18n::text("msg.shortcutBackendFailed").arg(QString::fromUtf8(setResult.standardError).trimmed());
        return result;
    }
    result.success = true;
    result.message = I18n::text("msg.shortcutInstalled").arg(QStringLiteral("gsettings"), QStringLiteral("GNOME"));
    return result;
}

PlatformShortcutResult PlatformShortcuts::removeGnome()
{
    PlatformShortcutResult result;
    const QString gsettings = ProcessRunner::findExecutable(QStringLiteral("gsettings"));
    if (gsettings.isEmpty()) {
        result.manual = true;
        result.message = manualInstructions();
        return result;
    }
    const QString mediaKeysSchema = QStringLiteral("org.gnome.settings-daemon.plugins.media-keys");
    const ProcessResult current = ProcessRunner::run(gsettings, {QStringLiteral("get"), mediaKeysSchema, QStringLiteral("custom-keybindings")}, 5000);
    if (!current.succeeded()) {
        result.message = I18n::text("msg.shortcutBackendFailed").arg(QString::fromUtf8(current.standardError).trimmed());
        return result;
    }
    QStringList kept;
    QRegularExpression quoted(QStringLiteral("'([^']*)'"));
    auto it = quoted.globalMatch(QString::fromUtf8(current.standardOutput));
    while (it.hasNext()) {
        const QString value = it.next().captured(1);
        if (!value.contains(QStringLiteral("/screenqueen-"))) {
            kept.append(value);
        }
    }
    QStringList quotedPaths;
    for (const QString& p : kept) {
        quotedPaths.append(QLatin1Char('\'') + p + QLatin1Char('\''));
    }
    const QString listLiteral = QLatin1Char('[') + quotedPaths.join(QStringLiteral(", ")) + QLatin1Char(']');
    ProcessRunner::run(gsettings, {QStringLiteral("set"), mediaKeysSchema, QStringLiteral("custom-keybindings"), listLiteral}, 5000);
    result.success = true;
    result.message = I18n::text("msg.shortcutRemoved").arg(QStringLiteral("gsettings"), QStringLiteral("GNOME"));
    return result;
}

bool PlatformShortcuts::writeWithBackup(const QString& path, const QString& content, QString* backupPath,
                                        QString* errorMessage)
{
    if (backupPath != nullptr) {
        backupPath->clear();
    }
    QString backup = path + QStringLiteral(".screenqueen-backup-")
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmsszzz"));
    int suffix = 1;
    while (QFile::exists(backup)) {
        backup = path + QStringLiteral(".screenqueen-backup-")
            + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmsszzz"))
            + QLatin1Char('-') + QString::number(suffix++);
    }
    if (QFile::exists(path)) {
        if (!QFile::copy(path, backup)) {
            if (errorMessage != nullptr) {
                *errorMessage = I18n::text("msg.cannotWriteFile").arg(path, QStringLiteral("backup falhou"));
            }
            return false;
        }
        if (backupPath != nullptr) {
            *backupPath = backup;
        }
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotWriteFile").arg(path, file.errorString());
        }
        return false;
    }
    const QByteArray payload = content.toUtf8();
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotWriteFile").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}
