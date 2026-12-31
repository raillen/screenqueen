#include "core/PlatformCapture.h"

#include "core/ProcessRunner.h"

#include <QCoreApplication>
#include <QCursor>
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#endif
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QRandomGenerator>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

namespace {

constexpr const char* kPortalService = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalObjectPath = "/org/freedesktop/portal/desktop";
constexpr const char* kPortalScreenshotInterface = "org.freedesktop.portal.Screenshot";
constexpr const char* kPortalRequestInterface = "org.freedesktop.portal.Request";

#ifndef Q_OS_MACOS
[[maybe_unused]] QString cleanProcessError(const ProcessResult& result, const QString& action)
{
    QString detail = QString::fromUtf8(result.standardError).trimmed();
    if (detail.isEmpty()) {
        detail = QString::fromUtf8(result.standardOutput).trimmed();
    }
    if (detail.isEmpty()) {
        detail = result.errorMessage;
    }
    if (detail.isEmpty()) {
        detail = QStringLiteral("%1 saiu com código %2").arg(action).arg(result.exitCode);
    }
    return QStringLiteral("%1: %2").arg(action, detail);
}
#endif

} // namespace

#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
class PortalResponseReceiver : public QObject {
    Q_OBJECT
public:
    bool received = false;
    uint response = 2;
    QVariantMap results;
    QEventLoop* loop = nullptr;

public slots:
    void onResponse(uint code, const QVariantMap& values)
    {
        received = true;
        response = code;
        results = values;
        if (loop != nullptr) {
            loop->quit();
        }
    }
};
#endif

QImage PlatformCapture::cropToRegion(const QImage& full, const QRect& fullGeometry, const QRect& region)
{
    if (full.isNull() || region.isEmpty()) {
        return QImage();
    }
    const QRect local = region.translated(-fullGeometry.topLeft());
    const QRect bounds = full.rect();
    const QRect clipped = local.intersected(bounds);
    if (clipped.isEmpty()) {
        return QImage();
    }
    return full.copy(clipped);
}

QString PlatformCapture::portalRequestPath(const QString& senderUniqueName, const QString& token)
{
    QString sender = senderUniqueName;
    if (sender.startsWith(QLatin1Char(':'))) {
        sender.remove(0, 1);
    }
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    return QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
}

QString PlatformCapture::portalUriFromResults(const QVariantMap& results)
{
    const QString uri = results.value(QStringLiteral("uri")).toString();
    if (uri.isEmpty()) {
        return QString();
    }
    return QUrl(uri).toLocalFile();
}

QRect PlatformCapture::virtualDesktopGeometry()
{
    const QList<QScreen*> screens = QGuiApplication::screens();
    QRect geometry;
    for (const QScreen* screen : screens) {
        if (screen != nullptr) {
            geometry = geometry.united(screen->geometry());
        }
    }
    return geometry;
}

PlatformCaptureResult PlatformCapture::grabVirtualDesktop()
{
    PlatformCaptureResult result;
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) == nullptr) {
        result.error = QStringLiteral("Captura X11/Qt requer QGuiApplication.");
        return result;
    }
    const QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.isEmpty()) {
        result.error = QStringLiteral("Nenhuma tela disponível para captura.");
        return result;
    }

    const QRect virtualGeometry = virtualDesktopGeometry();
    QImage composed(virtualGeometry.size(), QImage::Format_ARGB32_Premultiplied);
    composed.fill(Qt::transparent);
    {
        QPainter painter(&composed);
        for (const QScreen* screen : screens) {
            if (screen == nullptr) {
                continue;
            }
            QPixmap pixmap = const_cast<QScreen*>(screen)->grabWindow(0);
            if (pixmap.isNull()) {
                continue;
            }
            pixmap.setDevicePixelRatio(1.0);
            const QRect target(screen->geometry().topLeft() - virtualGeometry.topLeft(), screen->geometry().size());
            painter.drawPixmap(target, pixmap.scaled(target.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        }
    }
    if (composed.isNull()) {
        result.error = QStringLiteral("Não foi possível capturar a tela (grabWindow retornou vazio).");
        return result;
    }
    result.success = true;
    result.image = composed;
    return result;
}

PlatformCaptureResult PlatformCapture::grabScreenAtCursor()
{
    PlatformCaptureResult result;
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) == nullptr) {
        result.error = QStringLiteral("Captura X11/Qt requer QGuiApplication.");
        return result;
    }
    QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
    if (screen == nullptr) {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen == nullptr) {
        result.error = QStringLiteral("Nenhuma tela disponível para captura.");
        return result;
    }
    QPixmap pixmap = screen->grabWindow(0);
    if (pixmap.isNull()) {
        result.error = QStringLiteral("Não foi possível capturar a tela focada.");
        return result;
    }
    pixmap.setDevicePixelRatio(1.0);
    result.success = true;
    result.image = pixmap.toImage();
    return result;
}

PlatformCaptureResult PlatformCapture::grabScreenByName(const QString& outputName)
{
    const QString trimmed = outputName.trimmed();
    if (trimmed.isEmpty()) {
        return grabScreenAtCursor();
    }
    PlatformCaptureResult result;
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) == nullptr) {
        result.error = QStringLiteral("Captura X11/Qt requer QGuiApplication.");
        return result;
    }
    for (QScreen* screen : QGuiApplication::screens()) {
        if (screen != nullptr && screen->name().compare(trimmed, Qt::CaseInsensitive) == 0) {
            QPixmap pixmap = screen->grabWindow(0);
            if (pixmap.isNull()) {
                result.error = QStringLiteral("Não foi possível capturar o monitor %1.").arg(trimmed);
                return result;
            }
            pixmap.setDevicePixelRatio(1.0);
            result.success = true;
            result.image = pixmap.toImage();
            return result;
        }
    }
    result.error = QStringLiteral("Monitor %1 não encontrado.").arg(trimmed);
    return result;
}

PlatformCaptureResult PlatformCapture::grabRegion(const QRect& region)
{
    PlatformCaptureResult result = grabVirtualDesktop();
    if (!result.success) {
        return result;
    }
    const QImage cropped = cropToRegion(result.image, virtualDesktopGeometry(), region);
    if (cropped.isNull()) {
        PlatformCaptureResult failure;
        failure.error = QStringLiteral("Região fora dos limites da tela.");
        return failure;
    }
    result.image = cropped;
    return result;
}

bool PlatformCapture::portalAvailable()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || bus.interface() == nullptr) {
        return false;
    }
    return bus.interface()->isServiceRegistered(QString::fromLatin1(kPortalService));
#else
    return false;
#endif
}

PlatformCaptureResult PlatformCapture::capturePortal(bool interactive, int timeoutMs)
{
    PlatformCaptureResult result;
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        result.error = QStringLiteral("Portal XDG indisponível: sem sessão D-Bus.");
        return result;
    }

    const QString token = QStringLiteral("screenqueen_%1").arg(QRandomGenerator::global()->generate());
    const QString predictedPath = portalRequestPath(bus.baseService(), token);
    PortalResponseReceiver receiver;
    QEventLoop loop;
    receiver.loop = &loop;
    bus.connect(QString::fromLatin1(kPortalService), predictedPath, QString::fromLatin1(kPortalRequestInterface),
                QStringLiteral("Response"), &receiver, SLOT(onResponse(uint,QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("interactive"), interactive);
    options.insert(QStringLiteral("modal"), interactive);

    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalObjectPath),
        QString::fromLatin1(kPortalScreenshotInterface), QStringLiteral("Screenshot"));
    call << QString() << options;
    const QDBusMessage reply = bus.call(call, QDBus::Block, 10000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        result.error = QStringLiteral("Portal XDG recusou a captura: %1").arg(reply.errorMessage());
        return result;
    }
    QString handlePath = predictedPath;
    if (!reply.arguments().isEmpty()) {
        const QDBusObjectPath handle = qdbus_cast<QDBusObjectPath>(reply.arguments().first());
        if (!handle.path().isEmpty() && handle.path() != predictedPath) {
            handlePath = handle.path();
            bus.connect(QString::fromLatin1(kPortalService), handlePath, QString::fromLatin1(kPortalRequestInterface),
                        QStringLiteral("Response"), &receiver, SLOT(onResponse(uint,QVariantMap)));
        }
    }
    Q_UNUSED(handlePath);

    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    if (!receiver.received) {
        loop.exec();
    }
    if (!receiver.received) {
        result.error = QStringLiteral("Portal XDG não respondeu a tempo (tempo limite de %1 s).").arg(timeoutMs / 1000);
        return result;
    }
    if (receiver.response == 1) {
        result.cancelled = true;
        return result;
    }
    if (receiver.response != 0) {
        result.error = QStringLiteral("Portal XDG retornou erro %1 na captura.").arg(receiver.response);
        return result;
    }
    const QString path = portalUriFromResults(receiver.results);
    if (path.isEmpty()) {
        result.error = QStringLiteral("Portal XDG não retornou o arquivo da captura.");
        return result;
    }
    QImage image(path);
    if (image.isNull()) {
        result.error = QStringLiteral("Não foi possível ler a captura do Portal XDG (%1).").arg(path);
        return result;
    }
    result.success = true;
    result.image = image;
    return result;
#else
    Q_UNUSED(interactive)
    Q_UNUSED(timeoutMs)
    result.error = QStringLiteral("Portal XDG não disponível nesta plataforma.");
    return result;
#endif
}

PlatformCaptureResult PlatformCapture::captureMac(bool interactive, const QRect& region, bool includeCursor)
{
    PlatformCaptureResult result;
#if defined(Q_OS_MACOS)
    QString screencapture = ProcessRunner::findExecutable(QStringLiteral("screencapture"));
    if (screencapture.isEmpty()) {
        screencapture = QStringLiteral("/usr/sbin/screencapture");
    }
    if (!QFile::exists(screencapture)) {
        result.error = QStringLiteral("screencapture não encontrado.");
        return result;
    }
    QTemporaryDir directory;
    if (!directory.isValid()) {
        result.error = QStringLiteral("Não foi possível criar diretório temporário.");
        return result;
    }
    const QString output = directory.filePath(QStringLiteral("capture.png"));
    QStringList args;
    args << QStringLiteral("-x") << QStringLiteral("-t") << QStringLiteral("png");
    if (includeCursor) {
        args << QStringLiteral("-C");
    }
    if (interactive) {
        args << QStringLiteral("-i");
    }
    args << output;
    const ProcessResult process = ProcessRunner::run(screencapture, args, interactive ? -1 : 20000);
    if (!process.succeeded()) {
        result.error = cleanProcessError(process, QStringLiteral("screencapture"));
        return result;
    }
    QImage image(output);
    if (image.isNull()) {
        result.error = QStringLiteral("screencapture não gerou imagem.");
        return result;
    }
    if (!interactive && !region.isEmpty()) {
        image = cropToRegion(image, QRect(0, 0, image.width(), image.height()), region);
    }
    if (image.isNull()) {
        result.error = QStringLiteral("Região de captura inválida.");
        return result;
    }
    result.success = true;
    result.image = image;
#else
    Q_UNUSED(interactive)
    Q_UNUSED(region)
    Q_UNUSED(includeCursor)
    result.error = QStringLiteral("Captura macOS não disponível nesta plataforma.");
#endif
    return result;
}

PlatformCaptureResult PlatformCapture::captureMacWindow(bool interactive, int windowId, bool includeCursor)
{
    PlatformCaptureResult result;
#if defined(Q_OS_MACOS)
    QTemporaryDir directory;
    if (!directory.isValid()) {
        result.error = QStringLiteral("Não foi possível criar diretório temporário.");
        return result;
    }
    const QString output = directory.filePath(QStringLiteral("window.png"));
    QStringList args;
    args << QStringLiteral("-x") << QStringLiteral("-t") << QStringLiteral("png");
    if (includeCursor) {
        args << QStringLiteral("-C");
    }
    if (windowId >= 0) {
        args << QStringLiteral("-l") << QString::number(windowId) << output;
    } else if (interactive) {
        args << QStringLiteral("-w") << output;
    } else {
        result.error = QStringLiteral("Janela inválida para captura no macOS.");
        return result;
    }
    const ProcessResult process = ProcessRunner::run(QStringLiteral("/usr/sbin/screencapture"), args, -1);
    if (!process.succeeded()) {
        result.error = cleanProcessError(process, QStringLiteral("screencapture"));
        return result;
    }
    QImage image(output);
    if (image.isNull()) {
        result.cancelled = true;
        result.error = QStringLiteral("Nenhuma janela capturada.");
        return result;
    }
    result.success = true;
    result.image = image;
#else
    Q_UNUSED(interactive)
    Q_UNUSED(windowId)
    Q_UNUSED(includeCursor)
    result.error = QStringLiteral("Captura macOS não disponível nesta plataforma.");
#endif
    return result;
}

PlatformCaptureResult PlatformCapture::captureWindows(bool interactive, const QRect& region, bool includeCursor)
{
    PlatformCaptureResult result;
#if defined(Q_OS_WIN)
    Q_UNUSED(interactive)
    Q_UNUSED(includeCursor)
    const QString powershell = ProcessRunner::findExecutable(QStringLiteral("powershell"));
    if (powershell.isEmpty()) {
        result.error = QStringLiteral("PowerShell não encontrado.");
        return result;
    }
    QTemporaryDir directory;
    if (!directory.isValid()) {
        result.error = QStringLiteral("Não foi possível criar diretório temporário.");
        return result;
    }
    const QString output = directory.filePath(QStringLiteral("capture.png")).replace(QLatin1Char('/'), QLatin1Char('\\'));
    const QString script = QStringLiteral(
        "Add-Type -AssemblyName System.Windows.Forms,System.Drawing;"
        "$b=[System.Windows.Forms.SystemInformation]::VirtualScreen;"
        "$bmp=New-Object System.Drawing.Bitmap $b.Width,$b.Height;"
        "$g=[System.Drawing.Graphics]::FromImage($bmp);"
        "$g.CopyFromScreen($b.Left,$b.Top,0,0,$bmp.Size);"
        "$bmp.Save('%1',[System.Drawing.Imaging.ImageFormat]::Png);").arg(output);
    const ProcessResult process = ProcessRunner::run(powershell, {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), script}, 20000);
    if (!process.succeeded()) {
        result.error = cleanProcessError(process, QStringLiteral("PowerShell"));
        return result;
    }
    QImage image(output);
    if (image.isNull()) {
        result.error = QStringLiteral("PowerShell não gerou imagem.");
        return result;
    }
    if (!region.isEmpty()) {
        image = cropToRegion(image, QRect(0, 0, image.width(), image.height()), region);
    }
    result.success = !image.isNull();
    result.image = image;
#else
    Q_UNUSED(interactive)
    Q_UNUSED(region)
    Q_UNUSED(includeCursor)
    result.error = QStringLiteral("Captura Windows não disponível nesta plataforma.");
#endif
    return result;
}

PlatformCaptureResult PlatformCapture::captureWindowsActiveWindow(bool includeCursor)
{
    PlatformCaptureResult result;
#if defined(Q_OS_WIN)
    Q_UNUSED(includeCursor)
    const QString powershell = ProcessRunner::findExecutable(QStringLiteral("powershell"));
    if (powershell.isEmpty()) {
        result.error = QStringLiteral("PowerShell não encontrado.");
        return result;
    }
    const QString script =
        QStringLiteral("Add-Type 'using System;using System.Runtime.InteropServices;public struct RECT{public int Left,Top,Right,Bottom;}public class W{[DllImport(\"user32.dll\")]public static extern IntPtr GetForegroundWindow();[DllImport(\"user32.dll\")]public static extern bool GetWindowRect(IntPtr h,out RECT r);}';"
                       "$h=[W]::GetForegroundWindow();$r=New-Object RECT;[void][W]::GetWindowRect($h,[ref]$r);"
                       "Write-Output \"$($r.Left),$($r.Top),$($r.Right-$r.Left),$($r.Bottom-$r.Top)\"");
    const ProcessResult geometry = ProcessRunner::run(powershell, {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), script}, 10000);
    if (!geometry.succeeded()) {
        result.error = cleanProcessError(geometry, QStringLiteral("PowerShell"));
        return result;
    }
    const QStringList parts = QString::fromUtf8(geometry.standardOutput).trimmed().split(QLatin1Char(','));
    if (parts.size() != 4) {
        result.error = QStringLiteral("Não foi possível obter a geometria da janela ativa.");
        return result;
    }
    const QRect rect(parts.at(0).toInt(), parts.at(1).toInt(), parts.at(2).toInt(), parts.at(3).toInt());
    return captureWindows(false, rect, includeCursor);
#else
    Q_UNUSED(includeCursor)
    result.error = QStringLiteral("Captura Windows não disponível nesta plataforma.");
#endif
    return result;
}

#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
#include "PlatformCapture.moc"
#endif
