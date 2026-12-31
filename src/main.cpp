#include "core/ApplicationSettings.h"
#include "core/I18n.h"
#include "core/CaptureService.h"
#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "core/NiriClient.h"
#include "core/DesktopEnvironment.h"
#include "core/PlatformCapture.h"
#include "gui/ControlWindow.h"
#include "gui/EditorWindow.h"
#include "gui/SaveFileDialog.h"
#include "gui/ScrollCaptureIndicator.h"
#include "core/ScrollStitcher.h"
#include "gui/SelectionOverlay.h"
#include "gui/TrayApplication.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCursor>
#include <QEventLoop>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QMessageBox>
#include <QProcess>
#include <QScreen>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QElapsedTimer>
#include "core/ProcessRunner.h"
#include "core/ScrollCaptureSession.h"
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
                        const QRect& initialSelection, bool copyAllowed, QScreen* targetScreen = nullptr,
                        QApplication* application = nullptr)
{
    SelectionOverlayOptions overlayOptions;
    overlayOptions.settings = settings;
    overlayOptions.initialSelection = initialSelection;
    overlayOptions.copyAllowed = copyAllowed;
    overlayOptions.notifyOnFinish = true;

    SelectionOverlay overlay(image, overlayOptions);
    QImage pendingEditImage;
    QObject::connect(&overlay, &SelectionOverlay::editRequested, [&](const QImage& edited) {
        pendingEditImage = edited;
    });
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

    if (!pendingEditImage.isNull()) {
        const QString suggested = FileNaming::suggestedFilePath(settings.saveDirectory,
                                                               settings.fileNamePattern,
                                                               settings.imageFormat);
        EditorWindow editor(pendingEditImage, suggested, settings, true);
        editor.show();
        if (application != nullptr) {
            return application->exec();
        }
        return 0;
    }
    if (dialogResult == QDialog::Accepted && !overlay.lastSavedPath().isEmpty()) {
        QTextStream(stdout) << overlay.lastSavedPath() << '\n';
    }
    return 0;
}


int runScrollingCapture(QApplication& application, const ApplicationSettings& settings,
                        bool openEditor)
{
    // 1. Seleciona a área de rolagem via slurp (ou overlay próprio quando slurp não existe).
    QRect selectedRegion;
    const QString slurpBin = ProcessRunner::findExecutable(QStringLiteral("slurp"));
    if (!slurpBin.isEmpty()) {
        const ProcessResult sel = ProcessRunner::run(slurpBin, {}, 60000);
        if (!sel.succeeded()) {
            return 0;
        }
        const std::optional<QRect> parsed = SelectionParsing::parseRegion(QString::fromUtf8(sel.standardOutput).trimmed());
        if (!parsed.has_value()) {
            return 0;
        }
        selectedRegion = parsed.value();
    } else {
        const PlatformCaptureResult full = PlatformCapture::grabVirtualDesktop();
        if (!full.success || full.image.isNull()) {
            showError(I18n::text("capture.captureFailed"), full.error);
            return 1;
        }
        // Sem slurp disponível, usa toda a área virtual como região de rolagem.
        selectedRegion = full.image.rect();
    }
    const std::optional<QRect> region = selectedRegion;
    if (!region.has_value() || region->width() < 16 || region->height() < 16) {
        return 0;
    }

    // 2. Indicador com Esc / Concluir — posicionado fora da área selecionada quando possível
    ScrollCaptureIndicator indicator(region.value());
    indicator.show();
    bool stopRequested = false;
    QObject::connect(&indicator, &ScrollCaptureIndicator::cancelRequested, &indicator, [&]() {
        stopRequested = true;
        indicator.reject();
    });
    QObject::connect(&indicator, &ScrollCaptureIndicator::finishRequested, &indicator, [&]() {
        stopRequested = true;
        indicator.accept();
    });

    QEventLoop loop;
    QTimer pump;
    pump.setInterval(110);

    QImage stitched = CaptureService::grabRectangle(region.value(), settings.includeCursor);
    if (stitched.isNull()) {
        indicator.close();
        showError(I18n::text("capture.captureFailed"), I18n::text("msg.grimNoImage"));
        return 1;
    }
    QImage lastFrame = stitched;
    QElapsedTimer totalTimer;
    totalTimer.start();
    qint64 lastMoveMs = 0;
    bool movedOnce = false;
    int stableSamples = 0;
    int noGrowthCount = 0;

    QObject::connect(&pump, &QTimer::timeout, [&]() {
        loop.quit();
    });

    while (!stopRequested) {
        pump.start();
        loop.exec();
        if (stopRequested) break;

        QImage frame = CaptureService::grabRectangle(region.value(), settings.includeCursor);
        if (frame.isNull()) {
            continue;
        }
        const double delta = ScrollCaptureSession::meanAbsDiff(frame, lastFrame);
        lastFrame = frame;
        const qint64 nowMs = totalTimer.elapsed();

        if (delta > 1.5) {
            stableSamples = 0;
            lastMoveMs = nowMs;
            // Durante o movimento costuramos incrementalmente para não perder trechos em scroll rápido
            if (movedOnce) {
                const int beforeH = stitched.height();
                ScrollStitcher::appendStitched(frame, &stitched);
                if (stitched.height() > beforeH) noGrowthCount = 0;
            }
            movedOnce = true;
            continue;
        }

        ++stableSamples;
        if (stableSamples == 2 && movedOnce) {
            // Após assentar, garante que o último trecho estável esteja costurado
            const int beforeH = stitched.height();
            ScrollStitcher::appendStitched(frame, &stitched);
            if (stitched.height() == beforeH) {
                ++noGrowthCount;
            } else {
                noGrowthCount = 0;
            }
        }

        if (movedOnce && nowMs - lastMoveMs >= 2600) {
            break; // scroll parou — conclui automaticamente
        }
        if (nowMs >= 90000 || noGrowthCount >= 5 || stitched.height() >= 32000) {
            break;
        }
    }
    pump.stop();
    indicator.close();
    indicator.hide();
    application.processEvents();

    if (stitched.isNull()) {
        return 0;
    }

    // 3. Abre o editor completo (ou salva direto se --no-editor)
    if (openEditor) {
        const QString suggested = FileNaming::suggestedFilePath(settings.saveDirectory, settings.fileNamePattern, settings.imageFormat);
        EditorWindow editor(stitched, suggested, settings, true);
        editor.show();
        return application.exec();
    }
    QString savedPath, error;
    if (!saveImageDirectly(stitched, settings, &savedPath, &error)) {
        showError(I18n::text("common.saveCapture"), error);
        return 1;
    }
    QTextStream(stdout) << savedPath << '\n';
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
    I18n::initialize();
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setDesktopFileName(QStringLiteral("screenqueen"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/screenqueen.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(I18n::text("app.descriptionCli"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("comando"),
                                 I18n::text("msg.positionalHelpShort"));
    parser.addPositionalArgument(QStringLiteral("arquivo"),
                                 I18n::text("msg.fileArgHelp"));

    QCommandLineOption modeOption(QStringLiteral("mode"),
                                  I18n::text("msg.modeOptionHelp"),
                                  QStringLiteral("modo"), QStringLiteral("region"));
    QCommandLineOption regionOption(QStringLiteral("region"),
                                    I18n::text("msg.regionOptionHelp"),
                                    QStringLiteral("região"));
    QCommandLineOption outputOption(QStringLiteral("output"),
                                    I18n::text("msg.outputOptionHelp"),
                                    QStringLiteral("monitor"));
    QCommandLineOption windowOption(QStringLiteral("window-id"),
                                    I18n::text("msg.windowOptionHelp"),
                                    QStringLiteral("id"));
    QCommandLineOption delayOption(QStringLiteral("delay"),
                                   I18n::text("msg.delayOptionHelp"),
                                   QStringLiteral("segundos"));
    QCommandLineOption noEditorOption(QStringLiteral("no-editor"),
                                      I18n::text("msg.noEditorOptionHelp"));
    QCommandLineOption noCopyOption(QStringLiteral("no-copy"),
                                    I18n::text("msg.noCopyOptionHelp"));
    QCommandLineOption autostartOption(QStringLiteral("autostart"),
                                       I18n::text("msg.autostartOptionHelp"));
    QCommandLineOption noTrayOption(QStringLiteral("no-tray"),
                                    I18n::text("msg.noTrayOptionHelp"));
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
    I18n::setLanguage(settings.language);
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
            I18n::setLanguage(settings.language);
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
            showError(QStringLiteral("ScreenQueen"), I18n::text("msg.askImagePath"));
            return 2;
        }
        QImage image;
        if (!image.load(positional.at(1))) {
            showError(QStringLiteral("ScreenQueen"),
                      I18n::text("msg.saveFailedImage").arg(positional.at(1)));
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
                      I18n::text("msg.invalidMode").arg(parser.value(modeOption)));
            return 2;
        }

        CaptureOptions options;
        options.mode = mode.value();
        options.includeCursor = settings.includeCursor;

        if (parser.isSet(regionOption)) {
            const std::optional<QRect> region = SelectionParsing::parseRegion(parser.value(regionOption));
            if (!region.has_value()) {
                showError(QStringLiteral("ScreenQueen"),
                          I18n::text("msg.invalidRegion"));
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
                showError(QStringLiteral("ScreenQueen"), I18n::text("msg.invalidWindowId"));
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
                          I18n::text("msg.invalidDelay"));
                return 2;
            }
            delaySeconds = value;
        }
        if (delaySeconds > 0) {
            if (settings.notificationsEnabled) {
                DesktopIntegration::notify(QStringLiteral("ScreenQueen"),
                                           I18n::text("capture.capturingDelay").arg(delaySeconds));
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
                showError(I18n::text("capture.captureFailed"), screenCapture.message);
                return 1;
            }
            const bool isMultiScreenFallback = !niri.isAvailable() && QGuiApplication::screens().size() > 1;
            if (isMultiScreenFallback || imageExceedsScreenPhysicalSize(screenCapture.image, QGuiApplication::primaryScreen())) {
                return runEditorWindow(application, screenCapture.image, settings);
            }
            return runSelectionOverlay(screenCapture.image, settings, QRect(), copyAllowed, nullptr, &application);
        }

        if (options.mode == CaptureMode::Scrolling) {
            return runScrollingCapture(application, settings, openEditor);
        }

        const CaptureOutcome result = captureService.capture(options);
        if (result.cancelled) {
            return 0;
        }
        if (!result.success || result.image.isNull()) {
            showError(I18n::text("capture.captureFailed"), result.message);
            return 1;
        }

        if (options.mode == CaptureMode::Freeze) {
            QScreen* targetScreen = findScreenByName(options.outputName.value_or(QString()));
            if (targetScreen == nullptr) {
                targetScreen = QGuiApplication::screenAt(QCursor::pos());
            }
            if (targetScreen == nullptr) {
                targetScreen = QGuiApplication::primaryScreen();
            }
            return runSelectionOverlay(result.image, settings, result.image.rect(), copyAllowed, targetScreen, &application);
        }
        const bool directStitchedResult = options.mode == CaptureMode::Scrolling;
        if (!openEditor || directStitchedResult) {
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
                showError(I18n::text("common.saveCapture"), saveError);
                return 1;
            }
            QTextStream(stdout) << savedPath << '\n';
            if (settings.notificationsEnabled) {
                const QString message = copyFailed
                    ? I18n::text("capture.copiedWithIssue").arg(savedPath, clipboardError)
                    : savedPath;
                DesktopIntegration::notify(I18n::text("capture.captureSaved"), message);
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

        return runSelectionOverlay(result.image, settings, result.image.rect(), copyAllowed, targetScreen, &application);
    }

    showError(QStringLiteral("ScreenQueen"),
              I18n::text("msg.unknownCommand").arg(command));
    return 2;
}
