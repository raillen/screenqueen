#include "core/ShortcutInstaller.h"

#include "core/ProcessRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

ShortcutInstallResult ShortcutInstaller::install(const ShortcutBindings& bindings, const QString& executablePath,
                                                 const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = QStringLiteral("O config.kdl do niri não foi encontrado.");
        return result;
    }

    const QStringList validationErrors = NiriConfiguration::validateShortcutBindings(bindings);
    if (!validationErrors.isEmpty()) {
        result.message = validationErrors.join(QStringLiteral("\n"));
        return result;
    }
    if (bindings.all().join(QString()).trimmed().isEmpty()) {
        result.message = QStringLiteral("Nenhum atalho foi definido.");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = QStringLiteral("Não foi possível ler %1: %2").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    result.conflicts = NiriConfiguration::findBindConflicts(configurationText, bindings);
    if (!result.conflicts.isEmpty()) {
        result.message = QStringLiteral("Estes atalhos já estão em uso no niri: %1. Escolha outros antes de instalar.")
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
            : QStringLiteral("%1 (ATENÇÃO: não foi possível restaurar o backup %2).").arg(error, backupPath);
        return result;
    }

    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = QStringLiteral("O niri recusou a nova configuração e a anterior foi restaurada: %1").arg(error);
        } else {
            result.message = QStringLiteral("O niri recusou a nova configuração e falhou ao restaurar o backup %1: %2")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = QStringLiteral("Atalhos instalados. Backup: %1").arg(backupPath);
    return result;
}

ShortcutInstallResult ShortcutInstaller::remove(const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = QStringLiteral("O config.kdl do niri não foi encontrado.");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = QStringLiteral("Não foi possível ler %1: %2").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    if (!NiriConfiguration::hasShortcutBlock(configurationText)) {
        result.success = true;
        result.message = QStringLiteral("Não havia atalhos do ScreenQueen instalados.");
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
            : QStringLiteral("%1 (ATENÇÃO: não foi possível restaurar o backup %2).").arg(error, backupPath);
        return result;
    }
    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = QStringLiteral("O niri recusou a configuração sem os atalhos e o backup foi restaurado: %1").arg(error);
        } else {
            result.message = QStringLiteral("O niri recusou a configuração sem os atalhos e falhou ao restaurar o backup %1: %2")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = QStringLiteral("Atalhos removidos. Backup: %1").arg(backupPath);
    return result;
}

ShortcutInstallResult ShortcutInstaller::installSystemDefault(const QString& executablePath,
                                                              const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = QStringLiteral("O config.kdl do niri não foi encontrado.");
        return result;
    }
    if (executablePath.trimmed().isEmpty()) {
        result.message = QStringLiteral("O caminho do executável do ScreenQueen está vazio.");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = QStringLiteral("Não foi possível ler %1: %2").arg(path, file.errorString());
        return result;
    }
    QString configurationText = QString::fromUtf8(file.readAll());
    file.close();

    if (NiriConfiguration::hasSystemDefaultBlock(configurationText)) {
        result.success = true;
        result.message = QStringLiteral("O ScreenQueen já está definido como capturador padrão do niri.");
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
            result.message = QStringLiteral("Não foi possível mover o bloco de atalhos do ScreenQueen para dentro de binds { }: %1").arg(error);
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
        result.message = QStringLiteral("Estas teclas de captura já estão ligadas a outro comando no niri: %1. "
                                       "Altere esses binds antes de definir o ScreenQueen como padrão.")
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
            : QStringLiteral("%1 (ATENÇÃO: não foi possível restaurar o backup %2).").arg(error, backupPath);
        return result;
    }
    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = QStringLiteral("O niri recusou a nova configuração e a anterior foi restaurada: %1").arg(error);
        } else {
            result.message = QStringLiteral("O niri recusou a nova configuração e falhou ao restaurar o backup %1: %2")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = QStringLiteral("ScreenQueen definido como capturador padrão do niri (Print, Ctrl+Print e Alt+Print). "
                                    "Os binds nativos foram desativados de forma reversível. Backup: %1")
                         .arg(backupPath);
    return result;
}

ShortcutInstallResult ShortcutInstaller::removeSystemDefault(const QString& configurationPath)
{
    ShortcutInstallResult result;
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        result.message = QStringLiteral("O config.kdl do niri não foi encontrado.");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = QStringLiteral("Não foi possível ler %1: %2").arg(path, file.errorString());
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
        result.message = QStringLiteral("Não foi possível restaurar os binds nativos de captura.");
        return result;
    }

    if (!hadBlock && !restored) {
        result.success = true;
        result.message = QStringLiteral("O ScreenQueen não está definido como padrão do sistema.");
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
            : QStringLiteral("%1 (ATENÇÃO: não foi possível restaurar o backup %2).").arg(error, backupPath);
        return result;
    }
    if (!reloadNiri(&error)) {
        if (restoreBackup(path, backupPath)) {
            reloadNiri(nullptr);
            result.message = QStringLiteral("O niri recusou a configuração restaurada e o backup foi recuperado: %1").arg(error);
        } else {
            result.message = QStringLiteral("O niri recusou a configuração restaurada e falhou ao recuperar o backup %1: %2")
                                 .arg(backupPath, error);
        }
        return result;
    }

    result.success = true;
    result.message = QStringLiteral("Captura nativa do niri restaurada. Backup: %1").arg(backupPath);
    return result;
}

bool ShortcutInstaller::isSystemDefaultInstalled(const QString& configurationPath, QString* errorMessage)
{
    const QString path = resolvedConfigurationPath(configurationPath);
    if (path.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("O config.kdl do niri não foi encontrado.");
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível ler %1: %2").arg(path, file.errorString());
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
            *errorMessage = QStringLiteral("Não foi possível criar o backup %1.").arg(backupPath);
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
            *errorMessage = QStringLiteral("Não foi possível abrir %1: %2").arg(configurationPath, file.errorString());
        }
        return false;
    }
    const QByteArray payload = content.toUtf8();
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível gravar %1: %2").arg(configurationPath, file.errorString());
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
            *errorMessage = QStringLiteral("O comando niri não foi encontrado.");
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
            *errorMessage = detail.isEmpty() ? QStringLiteral("niri não recarregou a configuração.") : detail;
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
