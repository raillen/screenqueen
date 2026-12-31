#pragma once

#include <QByteArray>
#include <QRect>
#include <QString>

// Acesso aos dados de sessão de compositores Wayland além do niri.
// Toda a análise JSON é pura e testável; os métodos de consulta executam
// hyprctl/swaymsg via ProcessRunner e retornam vazio em caso de erro.
class CompositorClient {
public:
    static QRect parseHyprlandActiveWindowRect(const QByteArray& json);
    static QRect parseSwayFocusedWindowRect(const QByteArray& json);
    static QString parseHyprlandFocusedMonitorName(const QByteArray& json);
    static QString parseSwayFocusedOutputName(const QByteArray& json);

    static QRect hyprlandActiveWindowRect(QString* errorMessage = nullptr);
    static QRect swayFocusedWindowRect(QString* errorMessage = nullptr);
    static QString hyprlandFocusedMonitorName(QString* errorMessage = nullptr);
    static QString swayFocusedOutputName(QString* errorMessage = nullptr);
};
