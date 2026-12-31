#include "core/ApplicationSettings.h"
#include "core/CaptureService.h"
#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "core/NiriClient.h"
#include "gui/ControlWindow.h"
#include "gui/EditorWindow.h"
#include "gui/SaveFileDialog.h"
#include "gui/SelectionOverlay.h"
#include "gui/TrayApplication.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QEventLoop>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QMessageBox>
#include <QProcess>
#include <QScreen>
#include <QTextStream>
#include <QThread>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <optional>

namespace {

void showError(const QString& title, const QString& message)
{
    QTextStream(stderr) << title << ": " << message << '\n';
    QMessageBox::critical(nullptr, title, message);
}

bool saveImageDirectly(const QImage& image, const ApplicationSettings& settings,
                       QString* savedPath, QString* errorMessage)
{
    const QString path = FileNaming::suggestedFilePath(settings.saveDirectory, settings.fileNamePattern,
                                                       settings.imageFormat);
    return ImageFileWriter::saveImage(image, path, settings, savedPath, errorMessage);
}

bool imageExceedsScreenPhysicalSize(const QImage& image, const QScreen* screen)
{
    if (screen == nullptr) {
        return false;
    }
    const double ratio = std::max(1.0, screen->devicePixelRatio());
    const int physicalWidth = static_cast<int>(std::ceil(screen->geometry().width() * ratio)) + 2;
    const int physicalHeight = static_cast<int>(std::ceil(screen->geometry().height() * ratio)) + 2;
    return image.width() > physicalWidth || image.height() > physicalHeight;
}

QScreen* findScreenByName(const QString& outputName)
{
    if (outputName.trimmed().isEmpty()) {
        return nullptr;
    }
    for (QScreen* screen : QGuiApplication::screens()) {
        if (screen != nullptr && screen->name().compare(outputName.trimmed(), Qt::CaseInsensitive) == 0) {
            return screen;
        }
    }
    return nullptr;
}

int runSelectionOverlay(const QImage& image, const ApplicationSettings& settings,
                        const QRect& initialSelection, bool copyAllowed, QScreen* targetScreen = nullptr)
{
    SelectionOverlayOptions overlayOptions;
    overlayOptions.settings = settings;
    overlayOptions.initialSelection = initialSelection;
    overlayOptions.copyAllowed = copyAllowed;
    overlayOptions.notifyOnFinish = true;

    SelectionOverlay overlay(image, overlayOptions);
    if (targetScreen != nullptr) {
        (void)overlay.winId();
        if (overlay.windowHandle() != nullptr) {
            overlay.windowHandle()->setScreen(targetScreen);
        }
    }

    // Use an explicit QEventLoop tied only to QDialog::finished so hiding the overlay
    // while displaying native QColorDialog / QFileDialog never exits the session early.
    QEventLoop eventLoop;
    QDialog::DialogCode dialogResult = QDialog::Rejected;
    QObject::connect(&overlay, &QDialog::finished, &eventLoop, [&](int code) {
        dialogResult = static_cast<QDialog::DialogCode>(code);
        eventLoop.quit();
    });

    overlay.showFullScreen();
    overlay.raise();
    overlay.activateWindow();
    eventLoop.exec();

    if (dialogResult == QDialog::Accepted && !overlay.lastSavedPath().isEmpty()) {
        QTextStream(stdout) << overlay.lastSavedPath() << '\n';
    }
    return 0;
}

int runEditorWindow(QApplication& application, const QImage& image, const ApplicationSettings& settings)
{
    const QString suggested = FileNaming::suggestedFilePath(settings.saveDirectory,
                                                           settings.fileNamePattern,
                                                           settings.imageFormat);
    EditorWindow window(image, suggested, settings, true);
    window.show();
    return application.exec();
}

} // namespace

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ScreenQueen"));
    QApplication::setApplicationDisplayName(QStringLiteral("ScreenQueen"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setDesktopFileName(QStringLiteral("screenqueen"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/screenqueen.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Captura de tela para o niri, com seleção de região, janela ou monitor, "
        "anotações, marcações, setas, texto, pixelação e “Salvar como” no editor."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("comando"),
                                 QStringLiteral("capture, edit, settings, window ou tray (padrão: window)."));
    parser.addPositionalArgument(QStringLiteral("arquivo"),
                                 QStringLiteral("Imagem para o comando edit."));

    QCommandLineOption modeOption(QStringLiteral("mode"),
                                  QStringLiteral("Modo de captura: region, window, monitor, screen ou full."),
                                  QStringLiteral("modo"), QStringLiteral("region"));
    QCommandLineOption regionOption(QStringLiteral("region"),
                                    QStringLiteral("Região explícita no formato “x,y wxh”, em vez de abrir o seletor."),
                                    QStringLiteral("região"));
    QCommandLineOption outputOption(QStringLiteral("output"),
                                    QStringLiteral("Nome do monitor para captura direta (ex.: HDMI-A-1)."),
                                    QStringLiteral("monitor"));
    QCommandLineOption windowOption(QStringLiteral("window-id"),
                                    QStringLiteral("Id da janela para captura direta, sem abrir o seletor do niri."),
                                    QStringLiteral("id"));
    QCommandLineOption delayOption(QStringLiteral("delay"),
                                   QStringLiteral("Atraso em segundos antes de capturar (0 a 60)."),
                                   QStringLiteral("segundos"));
    QCommandLineOption noEditorOption(QStringLiteral("no-editor"),
                                      QStringLiteral("Salvar direto, sem abrir o editor de anotações."));
    QCommandLineOption noCopyOption(QStringLiteral("no-copy"),
                                    QStringLiteral("Não copiar a captura para a área de transferência."));
    QCommandLineOption autostartOption(QStringLiteral("autostart"),
                                       QStringLiteral("Uso pelo autostart: não abre janela quando a bandeja não existe."));
    QCommandLineOption noTrayOption(QStringLiteral("no-tray"),
                                    QStringLiteral("Não usar a bandeja; abrir a janela de controle."));
    parser.addOption(modeOption);
    parser.addOption(regionOption);
    parser.addOption(outputOption);
    parser.addOption(windowOption);
    parser.addOption(delayOption);
    parser.addOption(noEditorOption);
    parser.addOption(noCopyOption);
    parser.addOption(autostartOption);
    parser.addOption(noTrayOption);
    parser.process(application);

    const QStringList positional = parser.positionalArguments();
    const QString command = positional.isEmpty() ? QStringLiteral("window") : positional.first().toLower();

    SettingsRepository repository;
    QString settingsError;
    ApplicationSettings settings = repository.load(&settingsError);
    settings.validate();
    if (!settingsError.isEmpty()) {
        QTextStream(stderr) << settingsError << '\n';
    }

    if (command == QStringLiteral("window") || command == QStringLiteral("settings")
        || command == QStringLiteral("config")) {
        ControlWindow window(settings, QString(), repository);
        QObject::connect(&window, &ControlWindow::captureRequested, [](CaptureMode mode) {
            QProcess::startDetached(QCoreApplication::applicationFilePath(), {
                QStringLiteral("capture"), QStringLiteral("--mode"), captureModeName(mode),
            });
        });
        QObject::connect(&window, &ControlWindow::settingsApplied, [&](const ApplicationSettings& applied) {
            settings = applied;
            settings.validate();
        });
        QObject::connect(&window, &ControlWindow::quitRequested, &application, &QApplication::quit);
        if (command != QStringLiteral("window")) {
            window.navigateToPage(ControlWindow::Page::General);
        }
        window.show();
        return application.exec();
    }

    if (command == QStringLiteral("tray")) {
        QApplication::setQuitOnLastWindowClosed(false);
        TrayApplication tray(repository, settings, &application);
        TrayStartOptions trayOptions;
        trayOptions.preferTray = !parser.isSet(noTrayOption);
        trayOptions.showControlWindow = parser.isSet(noTrayOption);
        trayOptions.quietIfTrayUnavailable = parser.isSet(autostartOption);
        QString error;
        if (!tray.start(trayOptions, &error)) {
            QTextStream(stderr) << error << '\n';
            QMessageBox::critical(nullptr, QStringLiteral("ScreenQueen"), error);
            return 1;
        }
        if (!tray.hasInterface()) {
            return 0;
        }
        return application.exec();
    }

    if (command == QStringLiteral("edit")) {
        if (positional.size() < 2) {
            showError(QStringLiteral("ScreenQueen"), QStringLiteral("Informe o arquivo de imagem para editar."));
            return 2;
        }
        QImage image;
        if (!image.load(positional.at(1))) {
            showError(QStringLiteral("ScreenQueen"),
                      QStringLiteral("Não foi possível abrir a imagem: %1").arg(positional.at(1)));
            return 1;
        }
        EditorWindow window(image, QFileInfo(positional.at(1)).absoluteFilePath(), settings, false);
        window.show();
        return application.exec();
    }

    if (command == QStringLiteral("capture") || command == QStringLiteral("capturar")) {
        const std::optional<CaptureMode> mode = captureModeFromName(parser.value(modeOption));
        if (!mode.has_value()) {
            showError(QStringLiteral("ScreenQueen"),
                      QStringLiteral("Modo de captura inválido: %1").arg(parser.value(modeOption)));
            return 2;
        }

        CaptureOptions options;
        options.mode = mode.value();
        options.includeCursor = settings.includeCursor;

        if (parser.isSet(regionOption)) {
            const std::optional<QRect> region = SelectionParsing::parseRegion(parser.value(regionOption));
            if (!region.has_value()) {
                showError(QStringLiteral("ScreenQueen"),
                          QStringLiteral("Região inválida. Use “x,y wxh”, por exemplo: 100,100 640x480."));
                return 2;
            }
            options.region = region.value();
        }
        if (parser.isSet(outputOption)) {
            options.outputName = parser.value(outputOption);
        }
        if (parser.isSet(windowOption)) {
            bool ok = false;
            const int identifier = parser.value(windowOption).toInt(&ok);
            if (!ok || identifier < 0) {
                showError(QStringLiteral("ScreenQueen"), QStringLiteral("Id de janela inválido."));
                return 2;
            }
            options.windowId = identifier;
        }

        int delaySeconds = settings.captureDelaySeconds;
        if (parser.isSet(delayOption)) {
            bool ok = false;
            const int value = parser.value(delayOption).toInt(&ok);
            if (!ok || value < 0 || value > 60) {
                showError(QStringLiteral("ScreenQueen"),
                          QStringLiteral("Atraso inválido. Use um valor entre 0 e 60 segundos."));
                return 2;
            }
            delaySeconds = value;
        }
        if (delaySeconds > 0) {
            if (settings.notificationsEnabled) {
                DesktopIntegration::notify(QStringLiteral("ScreenQueen"),
                                           QStringLiteral("Capturando em %1 segundo(s)…").arg(delaySeconds));
            }
            QThread::msleep(static_cast<unsigned long>(delaySeconds) * 1000UL);
        }

        NiriClient niri;
        CaptureService captureService(&niri);
        const bool copyAllowed = !parser.isSet(noCopyOption);
        const bool openEditor = settings.openEditorAfterCapture && !parser.isSet(noEditorOption);

        if (openEditor && options.mode == CaptureMode::Region && !options.region.has_value()) {
            const CaptureOutcome screenCapture = captureService.captureFocusedOrFullScreen(options.includeCursor);
            if (!screenCapture.success || screenCapture.image.isNull()) {
                showError(QStringLiteral("Captura falhou"), screenCapture.message);
                return 1;
            }
            const bool isMultiScreenFallback = !niri.isAvailable() && QGuiApplication::screens().size() > 1;
            if (isMultiScreenFallback || imageExceedsScreenPhysicalSize(screenCapture.image, QGuiApplication::primaryScreen())) {
                return runEditorWindow(application, screenCapture.image, settings);
            }
            return runSelectionOverlay(screenCapture.image, settings, QRect(), copyAllowed);
        }

        const CaptureOutcome result = captureService.capture(options);
        if (result.cancelled) {
            return 0;
        }
        if (!result.success || result.image.isNull()) {
            showError(QStringLiteral("Captura falhou"), result.message);
            return 1;
        }

        if (!openEditor) {
            QString targetPath;
            if (settings.askWhereToSave) {
                const QString suggested = FileNaming::suggestedFilePath(
                    settings.saveDirectory, settings.fileNamePattern, settings.imageFormat);
                targetPath = SaveFileDialog::chooseSaveImagePath(nullptr, suggested, settings.imageFormat);
                if (targetPath.isEmpty()) {
                    return 0;
                }
            }
            QString clipboardError;
            bool copyFailed = false;
            if (settings.copyAfterCapture && copyAllowed) {
                if (!DesktopIntegration::copyImageToClipboard(result.image, &clipboardError)) {
                    copyFailed = true;
                    QTextStream(stderr) << clipboardError << '\n';
                }
            }
            QString savedPath;
            QString saveError;
            const bool savedOk = targetPath.isEmpty()
                ? saveImageDirectly(result.image, settings, &savedPath, &saveError)
                : ImageFileWriter::saveImage(result.image, targetPath, settings, &savedPath, &saveError);
            if (!savedOk) {
                showError(QStringLiteral("Salvar captura"), saveError);
                return 1;
            }
            QTextStream(stdout) << savedPath << '\n';
            if (settings.notificationsEnabled) {
                const QString message = copyFailed
                    ? QStringLiteral("%1 (falha ao copiar: %2)").arg(savedPath, clipboardError)
                    : savedPath;
                DesktopIntegration::notify(QStringLiteral("Captura salva"), message);
            }
            return 0;
        }

        QScreen* targetScreen = options.outputName.has_value()
            ? findScreenByName(options.outputName.value())
            : QGuiApplication::primaryScreen();
        if (targetScreen == nullptr) {
            targetScreen = QGuiApplication::primaryScreen();
        }
        const bool spansMultipleScreens = options.mode == CaptureMode::Full
            && QGuiApplication::screens().size() > 1;
        if (spansMultipleScreens || imageExceedsScreenPhysicalSize(result.image, targetScreen)) {
            return runEditorWindow(application, result.image, settings);
        }

        return runSelectionOverlay(result.image, settings, result.image.rect(), copyAllowed, targetScreen);
    }

    showError(QStringLiteral("ScreenQueen"),
              QStringLiteral("Comando desconhecido: %1\nComandos: capture, edit, settings, window, tray.").arg(command));
    return 2;
}
