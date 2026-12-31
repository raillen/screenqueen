#include "core/DesktopIntegration.h"
#include "core/DesktopEnvironment.h"
#include "core/I18n.h"

#include "core/ProcessRunner.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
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
#if defined(Q_OS_WIN)
    Q_UNUSED(errorMessage)
    QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"), QSettings::NativeFormat);
    if (enabled) {
        runKey.setValue(QStringLiteral("ScreenQueen"), QStringLiteral("\"%1\" tray --autostart").arg(executablePath));
    } else {
        runKey.remove(QStringLiteral("ScreenQueen"));
    }
    return true;
#elif defined(Q_OS_MACOS)
    const QString launchAgents = QDir::homePath() + QStringLiteral("/Library/LaunchAgents/io.github.raillen.screenqueen.plist");
    if (!enabled) {
        if (QFile::exists(launchAgents)) {
            QFile::remove(launchAgents);
        }
        return true;
    }
    QDir().mkpath(QFileInfo(launchAgents).absolutePath());
    QFile file(launchAgents);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) *errorMessage = file.errorString();
        return false;
    }
    file.write(QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                              "<plist version=\"1.0\"><dict><key>Label</key><string>io.github.raillen.screenqueen</string><key>ProgramArguments</key><array><string>%1</string><string>tray</string><string>--autostart</string></array></dict></plist>\n")
                   .arg(executablePath).toUtf8());
    file.close();
    return true;
#else
    const QString path = autostartFilePath();
    if (!enabled) {
        if (QFile::exists(path) && !QFile::remove(path)) {
            if (errorMessage != nullptr) {
                *errorMessage = I18n::text("msg.cannotRemoveFile").arg(path);
            }
            return false;
        }
        return true;
    }

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotCreatePath").arg(path, file.errorString());
        }
        return false;
    }
    const QByteArray payload = buildAutostartEntry(executablePath).toUtf8();
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotWriteFile").arg(path, file.errorString());
        }
        return false;
    }
    return true;
#endif
}

bool DesktopIntegration::copyImageToClipboard(const QImage& image, QString* errorMessage)
{
    if (image.isNull()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.noImageToCopy");
        }
        return false;
    }

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG")) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotConvertPng");
        }
        return false;
    }
    buffer.close();

    const QString wlCopy = DesktopEnvironment::prefersWlCopy()
        ? ProcessRunner::findExecutable(QStringLiteral("wl-copy")) : QString();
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
                ? I18n::text("msg.wlCopyFailedCode").arg(copyResult.exitCode)
                : I18n::text("msg.wlCopyFailedMsg").arg(detail);
        }
        return false;
    }

    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr) {
        QGuiApplication::clipboard()->setImage(image);
        return true;
    }

    if (errorMessage != nullptr) {
        *errorMessage = I18n::text("msg.cannotCopyClipboardInstall");
    }
    return false;
}

void DesktopIntegration::notify(const QString& title, const QString& message)
{
    if (DesktopEnvironment::platformName() == QStringLiteral("macos")) {
        QString safeTitle = title;
        QString safeBody = message;
        safeTitle.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        safeBody.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        const QString osascript = ProcessRunner::findExecutable(QStringLiteral("osascript"));
        if (!osascript.isEmpty()) {
            QProcess::startDetached(osascript, {
                QStringLiteral("-e"),
                QStringLiteral("display notification \"%1\" with title \"%2\"").arg(safeBody, safeTitle),
            });
        }
        return;
    }
    const QString notifySend = DesktopEnvironment::platformName() == QStringLiteral("linux")
        ? ProcessRunner::findExecutable(QStringLiteral("notify-send")) : QString();
    if (notifySend.isEmpty()) {
        return;
    }
    QProcess::startDetached(notifySend, {
        QStringLiteral("-a"), QStringLiteral("ScreenQueen"),
        QStringLiteral("-t"), QStringLiteral("4000"),
        title, message,
    });
}
