#pragma once

#include "core/ApplicationSettings.h"
#include "core/CaptureService.h"

#include <QLockFile>
#include <QObject>

class ControlWindow;
class QApplication;
class QMenu;
class QSystemTrayIcon;

struct TrayStartOptions {
    bool preferTray = true;
    bool showControlWindow = false;
    bool quietIfTrayUnavailable = false;
};

class TrayApplication : public QObject {
    Q_OBJECT

public:
    explicit TrayApplication(const SettingsRepository& repository, const ApplicationSettings& settings,
                             QApplication* application, QObject* parent = nullptr);
    ~TrayApplication() override;

    bool start(const TrayStartOptions& options, QString* errorMessage);
    void openSettings();
    bool hasInterface() const;
    ControlWindow* controlWindow() const;

private:
    void createTray();
    void createControlWindow();
    void updateMenu();
    void spawnCapture(CaptureMode mode);

    SettingsRepository m_repository;
    ApplicationSettings m_settings;
    QApplication* m_application;
    QSystemTrayIcon* m_trayIcon = nullptr;
    QMenu* m_menu = nullptr;
    ControlWindow* m_controlWindow = nullptr;
    bool m_hasInterface = false;
    QLockFile m_lockFile;
};
