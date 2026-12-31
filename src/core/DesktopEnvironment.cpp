#include "core/DesktopEnvironment.h"

#include <QGuiApplication>
#include <QSysInfo>

namespace {

bool containsAny(const QString& haystack, std::initializer_list<const char*> needles)
{
    for (const char* needle : needles) {
        if (haystack.contains(QLatin1String(needle))) {
            return true;
        }
    }
    return false;
}

} // namespace

QString DesktopEnvironment::platformName()
{
    const QString os = QSysInfo::productType().toLower();
    if (os == QStringLiteral("macos") || os == QStringLiteral("osx") || os == QStringLiteral("darwin")) {
        return QStringLiteral("macos");
    }
    if (os == QStringLiteral("windows")) {
        return QStringLiteral("windows");
    }
    return QStringLiteral("linux");
}

DesktopKind DesktopEnvironment::detectKind()
{
    return detectKind(QProcessEnvironment::systemEnvironment(), platformName());
}

DesktopKind DesktopEnvironment::detectKind(const QProcessEnvironment& env, const QString& platformName)
{
    const QString platform = platformName.toLower();
    if (platform == QStringLiteral("macos") || platform == QStringLiteral("osx")
        || platform == QStringLiteral("darwin")) {
        return DesktopKind::MacOs;
    }
    if (platform == QStringLiteral("windows") || platform == QStringLiteral("win")) {
        return DesktopKind::Windows;
    }

    const QString desktop = env.value(QStringLiteral("XDG_CURRENT_DESKTOP")).toLower();
    const QString sessionType = env.value(QStringLiteral("XDG_SESSION_TYPE")).toLower();
    const bool hasWayland = !env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty();
    const bool hasX11 = !env.value(QStringLiteral("DISPLAY")).isEmpty();

    if (containsAny(desktop, {"niri"}) || !env.value(QStringLiteral("NIRI_SOCKET")).isEmpty()) {
        return DesktopKind::Niri;
    }
    if (containsAny(desktop, {"hyprland"}) || !env.value(QStringLiteral("HYPRLAND_INSTANCE_SIGNATURE")).isEmpty()) {
        return DesktopKind::Hyprland;
    }
    if (containsAny(desktop, {"sway"}) || !env.value(QStringLiteral("SWAYSOCK")).isEmpty()) {
        return DesktopKind::Sway;
    }
    if (containsAny(desktop, {"gnome", "unity", "pantheon", "budgie"})) {
        return DesktopKind::Gnome;
    }
    if (containsAny(desktop, {"kde", "plasma"}) || env.value(QStringLiteral("KDE_FULL_SESSION")).toLower() == QStringLiteral("true")) {
        return DesktopKind::Kde;
    }
    if (containsAny(desktop, {"cosmic"})) {
        return DesktopKind::Cosmic;
    }
    if (sessionType == QStringLiteral("x11") || (hasX11 && !hasWayland)) {
        return DesktopKind::X11;
    }
    if (hasWayland || sessionType == QStringLiteral("wayland")) {
        return DesktopKind::Wlroots;
    }
    return DesktopKind::Unknown;
}

CaptureBackendKind DesktopEnvironment::detectCaptureBackend()
{
    return detectCaptureBackend(QProcessEnvironment::systemEnvironment(), platformName());
}

CaptureBackendKind DesktopEnvironment::detectCaptureBackend(const QProcessEnvironment& env, const QString& platformName)
{
    const QString forced = env.value(QStringLiteral("SCREENQUEEN_BACKEND")).trimmed().toLower();
    if (forced == QStringLiteral("wlr") || forced == QStringLiteral("grim")) {
        return CaptureBackendKind::WlrGrim;
    }
    if (forced == QStringLiteral("portal") || forced == QStringLiteral("xdg")) {
        return CaptureBackendKind::XdgPortal;
    }
    if (forced == QStringLiteral("x11")) {
        return CaptureBackendKind::X11;
    }
    const DesktopKind kind = detectKind(env, platformName);
    const bool x11Session = env.value(QStringLiteral("XDG_SESSION_TYPE")).toLower() == QStringLiteral("x11")
        || (!env.value(QStringLiteral("DISPLAY")).isEmpty()
            && env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty());

    switch (kind) {
    case DesktopKind::Niri:
    case DesktopKind::Hyprland:
    case DesktopKind::Sway:
    case DesktopKind::Wlroots:
    case DesktopKind::Unknown:
        return CaptureBackendKind::WlrGrim;
    case DesktopKind::Gnome:
    case DesktopKind::Kde:
    case DesktopKind::Cosmic:
        // Em sessões X11 clássicas o grab direto do Qt é mais confiável e não depende do portal.
        return x11Session ? CaptureBackendKind::X11 : CaptureBackendKind::XdgPortal;
    case DesktopKind::X11:
        return CaptureBackendKind::X11;
    case DesktopKind::MacOs:
        return CaptureBackendKind::MacOs;
    case DesktopKind::Windows:
        return CaptureBackendKind::Windows;
    }
    return CaptureBackendKind::WlrGrim;
}

ShortcutDesktopKind DesktopEnvironment::shortcutDesktopFor(DesktopKind kind)
{
    switch (kind) {
    case DesktopKind::Niri:
        return ShortcutDesktopKind::Niri;
    case DesktopKind::Sway:
        return ShortcutDesktopKind::Sway;
    case DesktopKind::Hyprland:
        return ShortcutDesktopKind::Hyprland;
    case DesktopKind::Gnome:
        return ShortcutDesktopKind::Gnome;
    default:
        return ShortcutDesktopKind::Unsupported;
    }
}

ShortcutDesktopKind DesktopEnvironment::detectShortcutDesktop()
{
    return shortcutDesktopFor(detectKind());
}

bool DesktopEnvironment::isWaylandSession(const QProcessEnvironment& env, const QString& platformName)
{
    const QString platform = platformName.toLower();
    if (platform == QStringLiteral("macos") || platform == QStringLiteral("windows")
        || platform == QStringLiteral("win") || platform == QStringLiteral("osx")) {
        return false;
    }
    return !env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty()
        || env.value(QStringLiteral("XDG_SESSION_TYPE")).toLower() == QStringLiteral("wayland");
}

bool DesktopEnvironment::prefersWlCopy()
{
    return prefersWlCopy(QProcessEnvironment::systemEnvironment(), platformName());
}

bool DesktopEnvironment::prefersWlCopy(const QProcessEnvironment& env, const QString& platformName)
{
    return isWaylandSession(env, platformName);
}

QString DesktopEnvironment::displayName(DesktopKind kind)
{
    switch (kind) {
    case DesktopKind::Niri: return QStringLiteral("niri");
    case DesktopKind::Hyprland: return QStringLiteral("Hyprland");
    case DesktopKind::Sway: return QStringLiteral("Sway");
    case DesktopKind::Wlroots: return QStringLiteral("Wayland (wlroots)");
    case DesktopKind::Gnome: return QStringLiteral("GNOME");
    case DesktopKind::Kde: return QStringLiteral("KDE Plasma");
    case DesktopKind::Cosmic: return QStringLiteral("COSMIC");
    case DesktopKind::X11: return QStringLiteral("X11");
    case DesktopKind::MacOs: return QStringLiteral("macOS");
    case DesktopKind::Windows: return QStringLiteral("Windows");
    case DesktopKind::Unknown: break;
    }
    return QStringLiteral("Desconhecido");
}
