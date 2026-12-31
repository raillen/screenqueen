#include "core/DesktopIntegration.h"

#include "core/ProcessRunner.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString quoteExecArgument(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

} // namespace

QString DesktopIntegration::autostartFilePath()
{
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    }
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.config");
    }
    return QDir::cleanPath(base) + QStringLiteral("/autostart/screenqueen.desktop");
}

QString DesktopIntegration::buildAutostartEntry(const QString& executablePath)
{
    QString entry;
    entry += QStringLiteral("[Desktop Entry]\n");
    entry += QStringLiteral("Type=Application\n");
    entry += QStringLiteral("Name=ScreenQueen\n");
    entry += QStringLiteral("Comment=Captura de tela com anotações\n");
    entry += QStringLiteral("Exec=") + quoteExecArgument(executablePath) + QStringLiteral(" tray --autostart\n");
    entry += QStringLiteral("Terminal=false\n");
    entry += QStringLiteral("X-GNOME-Autostart-enabled=true\n");
    return entry;
}

bool DesktopIntegration::setAutostartEnabled(bool enabled, const QString& executablePath, QString* errorMessage)
{
    const QString path = autostartFilePath();
    if (!enabled) {
        if (QFile::exists(path) && !QFile::remove(path)) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Não foi possível remover %1.").arg(path);
            }
            return false;
        }
        return true;
    }

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível criar %1: %2").arg(path, file.errorString());
        }
        return false;
    }
    const QByteArray payload = buildAutostartEntry(executablePath).toUtf8();
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível gravar %1: %2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

bool DesktopIntegration::copyImageToClipboard(const QImage& image, QString* errorMessage)
{
    if (image.isNull()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não há imagem para copiar.");
        }
        return false;
    }

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG")) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível converter a imagem para PNG.");
        }
        return false;
    }
    buffer.close();

    const QString wlCopy = ProcessRunner::findExecutable(QStringLiteral("wl-copy"));
    if (!wlCopy.isEmpty()) {
        const ProcessResult copyResult = ProcessRunner::runWithStandardInput(
            wlCopy, {QStringLiteral("--type"), QStringLiteral("image/png")}, png, 6000);
        if (copyResult.succeeded()) {
            return true;
        }
        if (errorMessage != nullptr) {
            QString detail = QString::fromUtf8(copyResult.standardError).trimmed();
            if (detail.isEmpty()) {
                detail = copyResult.errorMessage;
            }
            *errorMessage = detail.isEmpty()
                ? QStringLiteral("wl-copy falhou (código %1).").arg(copyResult.exitCode)
                : QStringLiteral("wl-copy falhou: %1").arg(detail);
        }
        return false;
    }

    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr) {
        QGuiApplication::clipboard()->setImage(image);
        return true;
    }

    if (errorMessage != nullptr) {
        *errorMessage = QStringLiteral("Não foi possível copiar para a área de transferência. Instale wl-clipboard.");
    }
    return false;
}

void DesktopIntegration::notify(const QString& title, const QString& message)
{
    const QString notifySend = ProcessRunner::findExecutable(QStringLiteral("notify-send"));
    if (notifySend.isEmpty()) {
        return;
    }
    QProcess::startDetached(notifySend, {
        QStringLiteral("-a"), QStringLiteral("ScreenQueen"),
        QStringLiteral("-t"), QStringLiteral("4000"),
        title, message,
    });
}
