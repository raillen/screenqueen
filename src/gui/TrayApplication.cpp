#include "gui/TrayApplication.h"

#include "gui/ControlWindow.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QMenu>
#include <QProcess>
#include <QSystemTrayIcon>

TrayApplication::TrayApplication(const SettingsRepository& repository, const ApplicationSettings& settings,
                                 QApplication* application, QObject* parent)
    : QObject(parent)
    , m_repository(repository)
    , m_settings(settings)
    , m_application(application)
    , m_lockFile(repository.configurationDirectory() + QStringLiteral("/tray.lock"))
{
}

TrayApplication::~TrayApplication()
{
    if (m_trayIcon != nullptr) {
        m_trayIcon->setContextMenu(nullptr);
    }
    delete m_controlWindow;
    delete m_menu;
}

bool TrayApplication::start(const TrayStartOptions& options, QString* errorMessage)
{
    QDir().mkpath(m_repository.configurationDirectory());
    if (!m_lockFile.tryLock(100)) {
        if (m_lockFile.removeStaleLockFile() && m_lockFile.tryLock(100)) {
            // Stale lock from a previous crash; continue.
        } else {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("O ScreenQueen já está em execução (bandeja ou janela de controle).");
            }
            return false;
        }
    }

    const bool cosmicDesktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toUpper().contains(QStringLiteral("COSMIC"));
    const bool trayAvailable = !options.showControlWindow
        && options.preferTray
        && m_settings.trayEnabled
        && !cosmicDesktop
        && QSystemTrayIcon::isSystemTrayAvailable();

    if (trayAvailable) {
        createTray();
        m_hasInterface = true;
        return true;
    }

    if (options.quietIfTrayUnavailable && !options.showControlWindow) {
        return true;
    }

    createControlWindow();
    m_hasInterface = true;
    return true;
}

bool TrayApplication::hasInterface() const
{
    return m_hasInterface;
}

ControlWindow* TrayApplication::controlWindow() const
{
    return m_controlWindow;
}

void TrayApplication::createControlWindow()
{
    const QString statusMessage = m_trayIcon != nullptr
        ? QString()
        : (m_settings.trayEnabled
               ? QStringLiteral("Bandeja do sistema indisponível neste ambiente (niri puro ou COSMIC). "
                                "Esta janela de controle substitui o ícone da bandeja.")
               : QStringLiteral("Ícone da bandeja desativado nas configurações; esta é a janela de controle."));
    m_controlWindow = new ControlWindow(m_settings, statusMessage, m_repository);
    connect(m_controlWindow, &ControlWindow::captureRequested, this, &TrayApplication::spawnCapture);
    connect(m_controlWindow, &ControlWindow::settingsApplied, this, [this](const ApplicationSettings& applied) {
        m_settings = applied;
        m_settings.validate();
        updateMenu();
    });
    m_controlWindow->setCloseHidesToTray(m_trayIcon != nullptr);
    connect(m_controlWindow, &ControlWindow::quitRequested, m_application, &QApplication::quit);
    m_controlWindow->show();
    m_controlWindow->raise();
    m_controlWindow->activateWindow();
}

void TrayApplication::createTray()
{
    m_menu = new QMenu();
    updateMenu();

    m_trayIcon = new QSystemTrayIcon(QIcon(QStringLiteral(":/icons/screenqueen.svg")), this);
    m_trayIcon->setToolTip(QStringLiteral("ScreenQueen — captura de tela com anotações"));
    m_trayIcon->setContextMenu(m_menu);
    m_trayIcon->show();

    if (m_controlWindow != nullptr) {
        m_controlWindow->setCloseHidesToTray(true);
    }

    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            spawnCapture(CaptureMode::Region);
        }
    });
}

void TrayApplication::updateMenu()
{
    if (m_menu == nullptr) {
        return;
    }
    m_menu->clear();

    auto addCaptureAction = [this](const QString& label, CaptureMode mode) {
        QAction* action = m_menu->addAction(label);
        connect(action, &QAction::triggered, this, [this, mode]() { spawnCapture(mode); });
        return action;
    };

    addCaptureAction(QStringLiteral("Capturar região (%1)").arg(m_settings.regionShortcut), CaptureMode::Region);
    addCaptureAction(QStringLiteral("Capturar janela (%1)").arg(m_settings.windowShortcut), CaptureMode::Window);
    addCaptureAction(QStringLiteral("Capturar monitor (%1)").arg(m_settings.monitorShortcut), CaptureMode::Monitor);
    addCaptureAction(QStringLiteral("Capturar todas as telas (%1)").arg(m_settings.fullShortcut), CaptureMode::Full);

    m_menu->addSeparator();
    QAction* settingsAction = m_menu->addAction(QStringLiteral("Configurações…"));
    connect(settingsAction, &QAction::triggered, this, &TrayApplication::openSettings);

    m_menu->addSeparator();
    QAction* quitAction = m_menu->addAction(QStringLiteral("Sair"));
    connect(quitAction, &QAction::triggered, m_application, &QApplication::quit);
}

void TrayApplication::openSettings()
{
    if (m_controlWindow == nullptr) {
        createControlWindow();
    }
    m_controlWindow->navigateToPage(ControlWindow::Page::General);
    m_controlWindow->show();
    m_controlWindow->raise();
    m_controlWindow->activateWindow();
}

void TrayApplication::spawnCapture(CaptureMode mode)
{
    QStringList arguments = {
        QStringLiteral("capture"),
        QStringLiteral("--mode"),
        captureModeName(mode),
    };
    const bool started = QProcess::startDetached(QCoreApplication::applicationFilePath(), arguments);
    if (!started && m_trayIcon != nullptr) {
        m_trayIcon->showMessage(QStringLiteral("ScreenQueen"),
                                QStringLiteral("Não foi possível iniciar a captura."),
                                QSystemTrayIcon::Warning);
    }
}
