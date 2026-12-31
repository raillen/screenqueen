#include "core/NiriClient.h"

#include "core/NiriConfiguration.h"
#include "core/ProcessRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>
#include <QThread>

namespace {

QString processFailureMessage(const ProcessResult& result, const QString& action)
{
    QString detail;
    const QString standardError = QString::fromUtf8(result.standardError).trimmed();
    const QString standardOutput = QString::fromUtf8(result.standardOutput).trimmed();
    if (!standardError.isEmpty()) {
        detail = standardError;
    } else if (!standardOutput.isEmpty()) {
        detail = standardOutput;
    } else if (!result.errorMessage.isEmpty()) {
        detail = result.errorMessage;
    }
    if (detail.isEmpty()) {
        return QStringLiteral("%1 falhou (código %2).").arg(action).arg(result.exitCode);
    }
    return QStringLiteral("%1 falhou: %2").arg(action, detail);
}

std::optional<QJsonObject> findWindowObject(const QJsonValue& value)
{
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        if (object.contains(QStringLiteral("id"))
            && (object.contains(QStringLiteral("app_id")) || object.contains(QStringLiteral("title"))
                || object.contains(QStringLiteral("pid")))) {
            return object;
        }
        for (const QJsonValue& child : object) {
            const std::optional<QJsonObject> found = findWindowObject(child);
            if (found.has_value()) {
                return found;
            }
        }
    } else if (value.isArray()) {
        for (const QJsonValue& child : value.toArray()) {
            const std::optional<QJsonObject> found = findWindowObject(child);
            if (found.has_value()) {
                return found;
            }
        }
    }
    return std::nullopt;
}

QSet<QString> listFiles(const QString& directoryPath)
{
    QSet<QString> files;
    QDir directory(directoryPath);
    const QFileInfoList entries = directory.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : entries) {
        files.insert(entry.absoluteFilePath());
    }
    return files;
}

} // namespace

NiriClient::NiriClient(QString executable)
{
    if (executable.trimmed().isEmpty()) {
        executable = ProcessRunner::findExecutable(QStringLiteral("niri"));
    }
    m_executable = executable;
}

bool NiriClient::isAvailable() const
{
    return !m_executable.isEmpty();
}

QString NiriClient::executable() const
{
    return m_executable;
}

std::optional<NiriWindowInfo> NiriClient::pickWindow(QString* errorMessage) const
{
    if (!isAvailable()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("O comando niri não foi encontrado.");
        }
        return std::nullopt;
    }

    const ProcessResult process = ProcessRunner::run(
        m_executable, {QStringLiteral("msg"), QStringLiteral("--json"), QStringLiteral("pick-window")}, -1);
    if (!process.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = processFailureMessage(process, QStringLiteral("niri msg pick-window"));
        }
        return std::nullopt;
    }

    const QJsonDocument document = QJsonDocument::fromJson(process.standardOutput);
    if (document.isNull()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Resposta inválida de niri msg pick-window.");
        }
        return std::nullopt;
    }

    const std::optional<QJsonObject> windowObject = findWindowObject(document.isArray()
                                                                        ? QJsonValue(document.array())
                                                                        : QJsonValue(document.object()));
    if (!windowObject.has_value()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Nenhuma janela foi retornada por niri msg pick-window.");
        }
        return std::nullopt;
    }

    NiriWindowInfo window;
    window.id = windowObject->value(QStringLiteral("id")).toInt(-1);
    window.title = windowObject->value(QStringLiteral("title")).toString();
    window.appId = windowObject->value(QStringLiteral("app_id")).toString();
    if (window.id < 0) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("A janela selecionada não possui um id válido.");
        }
        return std::nullopt;
    }
    return window;
}

std::optional<QString> NiriClient::focusedOutputName(QString* errorMessage) const
{
    if (!isAvailable()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("O comando niri não foi encontrado.");
        }
        return std::nullopt;
    }

    const ProcessResult process = ProcessRunner::run(
        m_executable, {QStringLiteral("msg"), QStringLiteral("--json"), QStringLiteral("focused-output")}, 10000);
    if (!process.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = processFailureMessage(process, QStringLiteral("niri msg focused-output"));
        }
        return std::nullopt;
    }
    const QJsonDocument document = QJsonDocument::fromJson(process.standardOutput);
    if (!document.isObject()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Resposta inválida de niri msg focused-output.");
        }
        return std::nullopt;
    }
    const QString name = document.object().value(QStringLiteral("name")).toString();
    if (name.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("O niri não retornou o nome da tela focada.");
        }
        return std::nullopt;
    }
    return name;
}

std::optional<QImage> NiriClient::screenshotWindow(int windowId, QString* errorMessage) const
{
    if (!isAvailable()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("O comando niri não foi encontrado.");
        }
        return std::nullopt;
    }

    const ScreenshotPathSetting screenshotSetting = NiriConfiguration::readScreenshotPathSetting();
    QString screenshotDirectory;
    if (screenshotSetting.enabled && !screenshotSetting.path.isEmpty()) {
        screenshotDirectory = QFileInfo(screenshotSetting.path).absolutePath();
    }

    QSet<QString> existingFiles;
    const bool canUseDisk = !screenshotDirectory.isEmpty() && QDir(screenshotDirectory).exists();
    if (canUseDisk) {
        existingFiles = listFiles(screenshotDirectory);
    }

    const qint64 actionStartedAt = QDateTime::currentMSecsSinceEpoch();
    const QStringList arguments = {
        QStringLiteral("msg"),
        QStringLiteral("action"),
        QStringLiteral("screenshot-window"),
        QStringLiteral("--id"),
        QString::number(windowId),
        QStringLiteral("--write-to-disk"),
        canUseDisk ? QStringLiteral("true") : QStringLiteral("false"),
        QStringLiteral("--show-pointer"),
        QStringLiteral("false"),
    };

    const ProcessResult action = ProcessRunner::run(m_executable, arguments, 15000);
    if (!action.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = processFailureMessage(action, QStringLiteral("niri screenshot-window"));
        }
        return std::nullopt;
    }

    if (canUseDisk) {
        for (int attempt = 0; attempt < 30; ++attempt) {
            QDir directory(screenshotDirectory);
            const QFileInfoList entries = directory.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Time);
            for (const QFileInfo& entry : entries) {
                if (existingFiles.contains(entry.absoluteFilePath())) {
                    continue;
                }
                if (entry.lastModified().toMSecsSinceEpoch() + 2000 < actionStartedAt) {
                    continue;
                }
                QImage image;
                if (image.load(entry.absoluteFilePath())) {
                    return image;
                }
            }
            QThread::msleep(100);
        }
    }

    const QString wlPaste = ProcessRunner::findExecutable(QStringLiteral("wl-paste"));
    if (!wlPaste.isEmpty()) {
        const ProcessResult clipboard = ProcessRunner::run(
            wlPaste, {QStringLiteral("--type"), QStringLiteral("image/png")}, 5000);
        if (clipboard.succeeded() && !clipboard.standardOutput.isEmpty()) {
            QImage image;
            if (image.loadFromData(clipboard.standardOutput, "PNG")) {
                return image;
            }
        }
    }

    if (errorMessage != nullptr) {
        *errorMessage = QStringLiteral("O niri capturou a janela, mas a imagem não pôde ser lida. "
                                       "Verifique o screenshot-path do niri ou instale wl-clipboard.");
    }
    return std::nullopt;
}
