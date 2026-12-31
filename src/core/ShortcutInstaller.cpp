#include "core/ShortcutInstaller.h"
#include "core/DesktopEnvironment.h"
#include "core/I18n.h"
#include "core/PlatformShortcuts.h"

#include "core/ProcessRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {
ShortcutInstallResult toShortcutResult(const PlatformShortcutResult& platformResult)
{
    ShortcutInstallResult result;
    result.success = platformResult.success;
    result.message = platformResult.message;
    result.backupPath = platformResult.backupPath;
    return result;
}
} // namespace

ShortcutInstallResult ShortcutInstaller::install(const ShortcutBindings& bindings, const QString& executablePath,
                                                 const QString& configurationPath)
{
    if (configurationPath.isEmpty()) {
        const ShortcutDesktopKind kind = DesktopEnvironment::detectShortcutDesktop();
        if (kind != ShortcutDesktopKind::Niri) {
            if (kind == ShortcutDesktopKind::Unsupported) {
                ShortcutInstallResult manual;
                manual.success = false;
                manual.message = PlatformShortcuts::manualInstructions();
                return manual;
            }
            return toShortcutResult(PlatformShortcuts::install(bindings, executablePath));
        }
    }
    return installInNiri(bindings, executablePath, configurationPath);
}

ShortcutInstallResult ShortcutInstaller::remove(const QString& configurationPath)
{
    if (configurationPath.isEmpty()) {
        const ShortcutDesktopKind kind = DesktopEnvironment::detectShortcutDesktop();
        if (kind != ShortcutDesktopKind::Niri) {
            if (kind == ShortcutDesktopKind::Unsupported) {
                ShortcutInstallResult manual;
                manual.message = PlatformShortcuts::manualInstructions();
                return manual;
            }
            return toShortcutResult(PlatformShortcuts::remove());
        }
    }
    return removeInNiri(configurationPath);
}

ShortcutInstallResult ShortcutInstaller::installInNiri(const ShortcutBindings& bindings, const QString& executablePath,
                                                       const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = I18n::text("msg.niriConfigNotFound");
        return result;
    }

    const QStringList validationErrors = NiriConfiguration::validateShortcutBindings(bindings);
    if (!validationErrors.isEmpty()) {
        result.message = validationErrors.join(QStringLiteral("\n"));
        return result;
    }
    if (bindings.all().join(QString()).trimmed().isEmpty()) {
        result.message = I18n::text("msg.noShortcutsDefined");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    result.conflicts = NiriConfiguration::findBindConflicts(configurationText, bindings);
    if (!result.conflicts.isEmpty()) {
        result.message = I18n::text("msg.shortcutsAlreadyInUse")
                             .arg(result.conflicts.join(QStringLiteral(", ")));
        return result;
    }

    const QString block = NiriConfiguration::buildShortcutBlock(bindings, executablePath);
    QString error;
    if (!NiriConfiguration::applyShortcutBlock(configurationText, block, &error)) {
        result.message = error;
        return result;
    }

    const QString backupPath = backupConfiguration(path, &error);
    if (backupPath.isEmpty()) {
        result.message = error;
        return result;
    }
    result.backupPath = backupPath;

    if (!writeConfiguration(path, configurationText, &error)) {
        const bool restored = restoreBackup(path, backupPath);
        result.message = restored
            ? error
            : I18n::text("msg.cannotRestoreBackup").arg(error, backupPath);
        return result;
    }

    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = I18n::text("msg.newConfigRejectedRestored").arg(error);
        } else {
            result.message = I18n::text("msg.newConfigRejectedRestoreFailed")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = I18n::text("msg.shortcutsInstalledBackup").arg(backupPath);
    return result;
}

ShortcutInstallResult ShortcutInstaller::removeInNiri(const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = I18n::text("msg.niriConfigNotFound");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    if (!NiriConfiguration::hasShortcutBlock(configurationText)) {
        result.success = true;
        result.message = I18n::text("msg.noInstalledShortcuts");
        return result;
    }

    QString error;
    if (!NiriConfiguration::removeShortcutBlock(configurationText, &error)) {
        result.message = error;
        return result;
    }

    const QString backupPath = backupConfiguration(path, &error);
    if (backupPath.isEmpty()) {
        result.message = error;
        return result;
    }
    result.backupPath = backupPath;

    if (!writeConfiguration(path, configurationText, &error)) {
        const bool restored = restoreBackup(path, backupPath);
        result.message = restored
            ? error
            : I18n::text("msg.cannotRestoreBackup").arg(error, backupPath);
        return result;
    }
    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = I18n::text("msg.removeFailedBackupOk").arg(error);
        } else {
            result.message = I18n::text("msg.removeFailedBackupFailed")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = I18n::text("msg.shortcutsRemovedBackup").arg(backupPath);
    return result;
}

ShortcutInstallResult ShortcutInstaller::installSystemDefault(const QString& executablePath,
                                                              const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = I18n::text("msg.niriConfigNotFound");
        return result;
    }
    if (executablePath.trimmed().isEmpty()) {
        result.message = I18n::text("msg.emptyExecutablePath");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    if (NiriConfiguration::hasSystemDefaultBlock(configurationText)) {
        result.success = true;
        result.message = I18n::text("msg.alreadySystemDefault");
        return result;
    }

    QString error;
    if (NiriConfiguration::hasShortcutBlock(configurationText)
        && !NiriConfiguration::isShortcutBlockInsideBinds(configurationText)) {
        const int blockStart = configurationText.indexOf(NiriConfiguration::markerStart());
        const int blockEnd = configurationText.indexOf(NiriConfiguration::markerEnd())
            + NiriConfiguration::markerEnd().size();
        QString existingBlock = configurationText.mid(blockStart, blockEnd - blockStart);
        if (!existingBlock.endsWith(QLatin1Char('\n'))) {
            existingBlock += QLatin1Char('\n');
        }
        if (!NiriConfiguration::removeShortcutBlock(configurationText, &error)
            || !NiriConfiguration::applyShortcutBlock(configurationText, existingBlock, &error)) {
            result.message = I18n::text("msg.cannotMoveShortcutBlock").arg(error);
            return result;
        }
    }

    QStringList conflicts;
    QString updatedText = configurationText;
    if (!NiriConfiguration::commentNiriScreenshotBinds(updatedText, &conflicts, &error)) {
        result.message = error;
        return result;
    }
    if (!conflicts.isEmpty()) {
        result.conflicts = conflicts;
        result.message = I18n::text("msg.shortcutsInUseByOther")
                             .arg(conflicts.join(QStringLiteral(", ")));
        return result;
    }

    const QString block = NiriConfiguration::buildSystemDefaultBlock(executablePath);
    if (!NiriConfiguration::applySystemDefaultBlock(updatedText, block, &error)) {
        result.message = error;
        return result;
    }

    const QString backupPath = backupConfiguration(path, &error);
    if (backupPath.isEmpty()) {
        result.message = error;
        return result;
    }
    result.backupPath = backupPath;

    if (!writeConfiguration(path, updatedText, &error)) {
        const bool restored = restoreBackup(path, backupPath);
        result.message = restored
            ? error
            : I18n::text("msg.cannotRestoreBackup").arg(error, backupPath);
        return result;
    }
    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = I18n::text("msg.newConfigRejectedRestored").arg(error);
        } else {
            result.message = I18n::text("msg.newConfigRejectedRestoreFailed")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = I18n::text("msg.setSystemDefaultSuccess")
                         .arg(backupPath);
    return result;
}

ShortcutInstallResult ShortcutInstaller::removeSystemDefault(const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = I18n::text("msg.niriConfigNotFound");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    const bool hadBlock = NiriConfiguration::hasSystemDefaultBlock(configurationText);
    QString updatedText = configurationText;
    QString error;
    if (!NiriConfiguration::removeSystemDefaultBlock(updatedText, &error)) {
        result.message = error;
        return result;
    }
    bool restored = false;
    if (!NiriConfiguration::restoreNiriScreenshotBinds(updatedText, &restored)) {
        result.message = I18n::text("msg.cannotRestoreNativeBinds");
        return result;
    }

    if (!hadBlock && !restored) {
        result.success = true;
        result.message = I18n::text("msg.notSystemDefault");
        return result;
    }

    const QString backupPath = backupConfiguration(path, &error);
    if (backupPath.isEmpty()) {
        result.message = error;
        return result;
    }
    result.backupPath = backupPath;

    if (!writeConfiguration(path, updatedText, &error)) {
        const bool restored = restoreBackup(path, backupPath);
        result.message = restored
            ? error
            : I18n::text("msg.cannotRestoreBackup").arg(error, backupPath);
        return result;
    }
    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = I18n::text("msg.restoreRejectedBackupOk").arg(error);
        } else {
            result.message = I18n::text("msg.restoreFailedAndBackupFailed")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = I18n::text("msg.nativeRestoredBackup").arg(backupPath);
    return result;
}

bool ShortcutInstaller::isSystemDefaultInstalled(const QString& configurationPath, QString* errorMessage)
{
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.niriConfigNotFound");
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        }
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    return NiriConfiguration::hasSystemDefaultBlock(text);
}

QString ShortcutInstaller::resolvedConfigurationPath(const QString& configurationPath)
{
    QString path = configurationPath.trimmed();
    if (path.isEmpty()) {
        path = NiriConfiguration::configFilePath();
    }
    path = QFileInfo(path).absoluteFilePath();
    if (!QFileInfo::exists(path)) {
        return QString();
    }
    const QFileInfo info(path);
    if (info.isSymLink()) {
        const QString canonical = info.canonicalFilePath();
        if (!canonical.isEmpty()) {
            return canonical;
        }
    }
    return path;
}

QString ShortcutInstaller::backupConfiguration(const QString& configurationPath, QString* errorMessage)
{
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString backupPath = configurationPath + QStringLiteral(".screenqueen-backup-") + timestamp;
    int suffix = 2;
    while (QFileInfo::exists(backupPath)) {
        backupPath = configurationPath + QStringLiteral(".screenqueen-backup-") + timestamp
            + QStringLiteral("-") + QString::number(suffix);
        ++suffix;
    }
    if (!QFile::copy(configurationPath, backupPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotCreateBackup").arg(backupPath);
        }
        return QString();
    }
    return backupPath;
}

bool ShortcutInstaller::writeConfiguration(const QString& configurationPath, const QString& content, QString* errorMessage)
{
    QSaveFile file(configurationPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotOpenPath").arg(configurationPath, file.errorString());
        }
        return false;
    }
    const QByteArray payload = content.toUtf8();
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotWriteFile").arg(configurationPath, file.errorString());
        }
        return false;
    }
    return true;
}

bool ShortcutInstaller::reloadNiri(QString* errorMessage)
{
    const QString niri = ProcessRunner::findExecutable(QStringLiteral("niri"));
    if (niri.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.niriCommandNotFound");
        }
        return false;
    }
    const ProcessResult process = ProcessRunner::run(
        niri, {QStringLiteral("msg"), QStringLiteral("action"), QStringLiteral("load-config-file")}, 8000);
    if (!process.succeeded()) {
        if (errorMessage != nullptr) {
            QString detail = QString::fromUtf8(process.standardError).trimmed();
            if (detail.isEmpty()) {
                detail = QString::fromUtf8(process.standardOutput).trimmed();
            }
            if (detail.isEmpty()) {
                detail = process.errorMessage;
            }
            *errorMessage = detail.isEmpty() ? I18n::text("msg.niriReloadFailed") : detail;
        }
        return false;
    }
    return true;
}

bool ShortcutInstaller::restoreBackup(const QString& configurationPath, const QString& backupPath)
{
    QFile backup(backupPath);
    if (!backup.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray payload = backup.readAll();
    backup.close();
    if (backup.error() != QFile::NoError) {
        return false;
    }

    QSaveFile target(configurationPath);
    if (!target.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (target.write(payload) != payload.size()) {
        target.cancelWriting();
        return false;
    }
    return target.commit();
}
