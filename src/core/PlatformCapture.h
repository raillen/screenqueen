#pragma once

#include <QImage>
#include <QRect>
#include <QString>
#include <QVariantMap>

struct PlatformCaptureResult {
    bool success = false;
    bool cancelled = false;
    QString error;
    QImage image;
};

class PlatformCapture {
public:
    // Helpers puros (testáveis sem display).
    static QImage cropToRegion(const QImage& full, const QRect& fullGeometry, const QRect& region);
    static QString portalRequestPath(const QString& senderUniqueName, const QString& token);
    static QString portalUriFromResults(const QVariantMap& results);
    static QRect virtualDesktopGeometry();

    // X11 / grab direto via Qt (também usado como fallback quando o portal não existe).
    static PlatformCaptureResult grabVirtualDesktop();
    static PlatformCaptureResult grabScreenAtCursor();
    static PlatformCaptureResult grabScreenByName(const QString& outputName);
    static PlatformCaptureResult grabRegion(const QRect& region);

    // XDG Desktop Portal (GNOME, KDE Plasma Wayland, COSMIC).
    static bool portalAvailable();
    static PlatformCaptureResult capturePortal(bool interactive, int timeoutMs = 120000);

    // macOS (CLI screencapture).
    static PlatformCaptureResult captureMac(bool interactive, const QRect& region, bool includeCursor);
    static PlatformCaptureResult captureMacWindow(bool interactive, int windowId, bool includeCursor);

    // Windows (PowerShell + System.Drawing).
    static PlatformCaptureResult captureWindows(bool interactive, const QRect& region, bool includeCursor);
    static PlatformCaptureResult captureWindowsActiveWindow(bool includeCursor);
};
