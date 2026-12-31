#pragma once

#include <QProcessEnvironment>
#include <QString>

enum class DesktopKind {
    Niri,
    Hyprland,
    Sway,
    Wlroots,
    Gnome,
    Kde,
    Cosmic,
    X11,
    MacOs,
    Windows,
    Unknown,
};

enum class CaptureBackendKind {
    Auto,
    WlrGrim,
    XdgPortal,
    X11,
    MacOs,
    Windows,
};

enum class ShortcutDesktopKind {
    Niri,
    Sway,
    Hyprland,
    Gnome,
    Unsupported,
};

// Detecção de ambiente sem estado global: tudo pode ser testado com um
// QProcessEnvironment e um nome de plataforma sintéticos.
class DesktopEnvironment {
public:
    static DesktopKind detectKind();
    static DesktopKind detectKind(const QProcessEnvironment& env, const QString& platformName);

    static CaptureBackendKind detectCaptureBackend();
    static CaptureBackendKind detectCaptureBackend(const QProcessEnvironment& env, const QString& platformName);

    static ShortcutDesktopKind shortcutDesktopFor(DesktopKind kind);
    static ShortcutDesktopKind detectShortcutDesktop();

    // O wl-copy só faz sentido em Wayland no Linux; nos demais casos usamos o QClipboard do Qt.
    static bool prefersWlCopy();
    static bool prefersWlCopy(const QProcessEnvironment& env, const QString& platformName);

    static bool isWaylandSession(const QProcessEnvironment& env, const QString& platformName);

    static QString displayName(DesktopKind kind);
    static QString platformName();
};
