#include "core/CaptureService.h"

#include "core/CompositorClient.h"
#include "core/PlatformCapture.h"
#include "core/I18n.h"

#include "core/ProcessRunner.h"
#include "core/ScrollCaptureSession.h"

#include <QCursor>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QScreen>
#include <QTemporaryDir>
#include <QThread>

namespace {

QString processFailure(const ProcessResult& result, const QString& action)
{
    QString detail = QString::fromUtf8(result.standardError).trimmed();
    if (detail.isEmpty()) {
        detail = QString::fromUtf8(result.standardOutput).trimmed();
    }
    if (detail.isEmpty()) {
        detail = result.errorMessage;
    }
    if (detail.isEmpty()) {
        return I18n::text("msg.processFailedCode").arg(action).arg(result.exitCode);
    }
    return I18n::text("msg.processFailedMsg").arg(action, detail);
}

bool looksCancelled(const QString& message)
{
    const QString lower = message.toLower();
    return lower.contains(QStringLiteral("cancel")) || lower.contains(QStringLiteral("canceled"))
        || lower.contains(QStringLiteral("cancelled"));
}

CaptureOutcome cancelledOutcome()
{
    CaptureOutcome outcome;
    outcome.cancelled = true;
    return outcome;
}

} // namespace

QString captureModeName(CaptureMode mode)
{
    switch (mode) {
    case CaptureMode::Region:
        return QStringLiteral("region");
    case CaptureMode::Window:
        return QStringLiteral("window");
    case CaptureMode::Monitor:
        return QStringLiteral("monitor");
    case CaptureMode::Screen:
        return QStringLiteral("screen");
    case CaptureMode::Full:
        return QStringLiteral("full");
    case CaptureMode::Scrolling:
        return QStringLiteral("scroll");
    case CaptureMode::Freeze:
        return QStringLiteral("freeze");
    }
    return QStringLiteral("region");
}

QString captureModeDescription(CaptureMode mode)
{
    switch (mode) {
    case CaptureMode::Region:
        return I18n::text("msg.selectRegionPrompt");
    case CaptureMode::Window:
        return I18n::text("msg.selectWindowPrompt");
    case CaptureMode::Monitor:
        return I18n::text("msg.selectMonitorPrompt");
    case CaptureMode::Screen:
        return I18n::text("msg.captureFocusedAction");
    case CaptureMode::Full:
        return I18n::text("capture.allScreens");
    case CaptureMode::Scrolling:
        return QStringLiteral("Captura de rolagem");
    case CaptureMode::Freeze:
        return QStringLiteral("Captura congelada (menus abertos)");
    }
    return QString();
}

std::optional<CaptureMode> captureModeFromName(const QString& name)
{
    const QString normalized = name.trimmed().toLower();
    if (normalized == QStringLiteral("region") || normalized == QStringLiteral("região")) {
        return CaptureMode::Region;
    }
    if (normalized == QStringLiteral("window") || normalized == QStringLiteral("janela")) {
        return CaptureMode::Window;
    }
    if (normalized == QStringLiteral("monitor") || normalized == QStringLiteral("tela")) {
        return CaptureMode::Monitor;
    }
    if (normalized == QStringLiteral("screen") || normalized == QStringLiteral("tela-focada")
        || normalized == QStringLiteral("focused-screen")) {
        return CaptureMode::Screen;
    }
    if (normalized == QStringLiteral("full") || normalized == QStringLiteral("all") || normalized == QStringLiteral("tudo")) {
        return CaptureMode::Full;
    }
    if (normalized == QStringLiteral("scroll") || normalized == QStringLiteral("scrolling") || normalized == QStringLiteral("rolagem")) {
        return CaptureMode::Scrolling;
    }
    if (normalized == QStringLiteral("freeze") || normalized == QStringLiteral("frozen") || normalized == QStringLiteral("congelar")) {
        return CaptureMode::Freeze;
    }
    return std::nullopt;
}

namespace SelectionParsing {

std::optional<QRect> parseRegion(const QString& text)
{
    static const QRegularExpression expression(
        QStringLiteral("^\\s*(-?\\d+),(-?\\d+)\\s+(\\d+)x(\\d+)\\s*$"));
    const QRegularExpressionMatch match = expression.match(text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }

    const int x = match.captured(1).toInt();
    const int y = match.captured(2).toInt();
    const int width = match.captured(3).toInt();
    const int height = match.captured(4).toInt();
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }
    return QRect(x, y, width, height);
}

std::optional<OutputSelection> parseOutput(const QString& text)
{
    const QString trimmed = text.trimmed();
    const int separator = trimmed.indexOf(QLatin1Char('|'));
    QString name;
    QString geometryText = trimmed;
    if (separator >= 0) {
        name = trimmed.left(separator).trimmed();
        geometryText = trimmed.mid(separator + 1).trimmed();
    }

    const std::optional<QRect> geometry = parseRegion(geometryText);
    if (!geometry.has_value()) {
        return std::nullopt;
    }

    OutputSelection selection;
    selection.outputName = name;
    selection.geometry = geometry.value();
    return selection;
}

} // namespace SelectionParsing

CaptureService::CaptureService(const NiriClient* niriClient, CaptureBackendKind backendOverride)
    : m_niriClient(niriClient)
    , m_backendOverride(backendOverride)
{
}

CaptureBackendKind CaptureService::backend() const
{
    if (m_backendOverride != CaptureBackendKind::Auto) {
        return m_backendOverride;
    }
    return DesktopEnvironment::detectCaptureBackend();
}

bool CaptureService::usesWlrGrim() const
{
    return backend() == CaptureBackendKind::WlrGrim;
}

bool CaptureService::usesPortal() const
{
    return backend() == CaptureBackendKind::XdgPortal;
}

bool CaptureService::isMacOrWindows() const
{
    const CaptureBackendKind kind = backend();
    return kind == CaptureBackendKind::MacOs || kind == CaptureBackendKind::Windows;
}

std::optional<QString> CaptureService::focusedOutputForCurrentSession(QString* errorMessage) const
{
    if (m_niriClient != nullptr && m_niriClient->isAvailable()) {
        return m_niriClient->focusedOutputName(errorMessage);
    }
    const DesktopKind kind = DesktopEnvironment::detectKind();
    if (kind == DesktopKind::Hyprland) {
        const QString name = CompositorClient::hyprlandFocusedMonitorName(errorMessage);
        return name.isEmpty() ? std::nullopt : std::optional<QString>(name);
    }
    if (kind == DesktopKind::Sway) {
        const QString name = CompositorClient::swayFocusedOutputName(errorMessage);
        return name.isEmpty() ? std::nullopt : std::optional<QString>(name);
    }
    // Em ambientes sem consulta de monitor focado (GNOME/KDE), deixa a captura portal usar a tela atual.
    QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
    if (screen == nullptr) {
        screen = QGuiApplication::primaryScreen();
    }
    return screen != nullptr ? std::optional<QString>(screen->name()) : std::nullopt;
}

QImage CaptureService::grabRegionWithActiveBackend(const QRect& region, bool includeCursor) const
{
    return grabRectangle(region, includeCursor, m_backendOverride);
}

QImage CaptureService::grabRectangle(const QRect& region, bool includeCursor, CaptureBackendKind backendKind)
{
    if (region.width() <= 0 || region.height() <= 0) {
        return QImage();
    }
    const CaptureBackendKind effective = backendKind != CaptureBackendKind::Auto
        ? backendKind : DesktopEnvironment::detectCaptureBackend();
    if (effective == CaptureBackendKind::WlrGrim) {
        return grabRectangleWithGrim(region, includeCursor);
    }
    if (effective == CaptureBackendKind::XdgPortal || effective == CaptureBackendKind::X11) {
        const PlatformCaptureResult r = PlatformCapture::grabRegion(region);
        return r.success ? r.image : QImage();
    }
    if (effective == CaptureBackendKind::MacOs) {
        return PlatformCapture::captureMac(false, region, includeCursor).image;
    }
    if (effective == CaptureBackendKind::Windows) {
        return PlatformCapture::captureWindows(false, region, includeCursor).image;
    }
    return QImage();
}

QImage CaptureService::grabRectangleWithGrim(const QRect& region, bool includeCursor)
{
    if (region.width() <= 0 || region.height() <= 0) {
        return QImage();
    }
    QStringList args;
    if (includeCursor) args << QStringLiteral("-c");
    args << QStringLiteral("-g")
         << QStringLiteral("%1,%2 %3x%4").arg(region.x()).arg(region.y()).arg(region.width()).arg(region.height())
         << QStringLiteral("-");
    const ProcessResult res = ProcessRunner::run(QStringLiteral("grim"), args, 6000);
    if (!res.succeeded()) return QImage();
    QImage img;
    img.loadFromData(res.standardOutput, "PNG");
    return img;
}

CaptureOutcome CaptureService::capture(const CaptureOptions& options) const
{
    switch (options.mode) {
    case CaptureMode::Region:
        return captureRegion(options);
    case CaptureMode::Window:
        return captureWindow(options);
    case CaptureMode::Monitor:
        return captureMonitor(options);
    case CaptureMode::Screen:
        return captureScreen(options);
    case CaptureMode::Full:
        return captureFull(options);
    case CaptureMode::Scrolling:
        return captureScrollingRegion(options.includeCursor);
    case CaptureMode::Freeze:
        return captureFrozenScreen(options.includeCursor, options.outputName.value_or(QString()));
    }
    return CaptureOutcome {};
}

CaptureOutcome CaptureService::captureFocusedOrFullScreen(bool includeCursor) const
{
    CaptureOptions options;
    options.includeCursor = includeCursor;
    if (usesWlrGrim() && ((m_niriClient != nullptr && m_niriClient->isAvailable())
                          || DesktopEnvironment::detectKind() != DesktopKind::Wlroots)) {
        QString error;
        const std::optional<QString> focusedOutput = focusedOutputForCurrentSession(&error);
        if (m_niriClient != nullptr && m_niriClient->isAvailable()) {
            if (!focusedOutput.has_value() || focusedOutput->isEmpty()) {
                CaptureOutcome outcome;
                outcome.message = error.isEmpty()
                    ? I18n::text("msg.cannotIdentifyFocusedScreen")
                    : error;
                return outcome;
            }
            options.outputName = focusedOutput.value();
            return captureScreen(options);
        }
        if (focusedOutput.has_value() && !focusedOutput->isEmpty()) {
            options.outputName = focusedOutput.value();
            return captureScreen(options);
        }
    }
    return captureFull(options);
}

CaptureOutcome CaptureService::captureRegion(const CaptureOptions& options) const
{
    if (usesWlrGrim() && !options.region.has_value() && ProcessRunner::findExecutable(QStringLiteral("slurp")).isEmpty()) {
        if (!PlatformCapture::portalAvailable()) {
            CaptureOutcome out;
            out.message = I18n::text("msg.slurpNotFound");
            return out;
        }
        const PlatformCaptureResult r = PlatformCapture::capturePortal(true);
        CaptureOutcome outcome;
        outcome.success = r.success;
        outcome.cancelled = r.cancelled;
        outcome.message = r.error;
        outcome.image = r.image;
        outcome.description = I18n::text("capture.region");
        return outcome;
    }
    if (!usesWlrGrim()) {
        if (!options.region.has_value()) {
            if (usesPortal()) {
                const PlatformCaptureResult r = PlatformCapture::capturePortal(true);
                CaptureOutcome outcome;
                outcome.success = r.success;
                outcome.cancelled = r.cancelled;
                outcome.message = r.error;
                outcome.image = r.image;
                outcome.description = I18n::text("capture.region");
                return outcome;
            }
            if (isMacOrWindows()) {
                const PlatformCaptureResult r = PlatformCapture::captureMac(true, QRect(), options.includeCursor);
                CaptureOutcome outcome;
                outcome.success = r.success;
                outcome.cancelled = r.cancelled;
                outcome.message = r.error;
                outcome.image = r.image;
                outcome.description = I18n::text("capture.region");
                return outcome;
            }
        }
    }
    if (options.region.has_value()) {
        if (options.region->width() <= 0 || options.region->height() <= 0) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.regionInvalidDetail");
            return outcome;
        }
        const QRect region = options.region.value();
        if (!usesWlrGrim()) {
            const QImage image = grabRegionWithActiveBackend(region, options.includeCursor);
            if (image.isNull()) {
                CaptureOutcome outcome;
                outcome.message = I18n::text("msg.grimNoImage");
                return outcome;
            }
            CaptureOutcome outcome;
            outcome.success = true;
            outcome.image = image;
            outcome.description = I18n::text("msg.regionLabel").arg(region.width()).arg(region.height());
            return outcome;
        }
        QStringList arguments = {
            QStringLiteral("-g"),
            QStringLiteral("%1,%2 %3x%4").arg(region.x()).arg(region.y()).arg(region.width()).arg(region.height()),
        };
        if (options.includeCursor) {
            arguments.prepend(QStringLiteral("-c"));
        }
        return captureWithGrim(arguments, I18n::text("msg.regionLabel").arg(region.width()).arg(region.height()));
    }

    CaptureOutcome selection = runInteractiveSelection(false);
    if (!selection.success) {
        return selection;
    }

    const std::optional<QRect> parsed = SelectionParsing::parseRegion(selection.message);
    if (!parsed.has_value()) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.cannotParseRegion");
        return outcome;
    }
    const QRect region = parsed.value();
    if (!usesWlrGrim()) {
        const QImage image = grabRegionWithActiveBackend(region, options.includeCursor);
        if (image.isNull()) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.grimNoImage");
            return outcome;
        }
        CaptureOutcome outcome;
        outcome.success = true;
        outcome.image = image;
        outcome.description = I18n::text("msg.regionLabel").arg(region.width()).arg(region.height());
        return outcome;
    }
    QStringList arguments = {
        QStringLiteral("-g"),
        QStringLiteral("%1,%2 %3x%4").arg(region.x()).arg(region.y()).arg(region.width()).arg(region.height()),
    };
    if (options.includeCursor) {
        arguments.prepend(QStringLiteral("-c"));
    }
    return captureWithGrim(arguments, I18n::text("msg.regionLabel").arg(region.width()).arg(region.height()));
}

CaptureOutcome CaptureService::captureWindow(const CaptureOptions& options) const
{
    if (!usesWlrGrim()) {
        if (usesPortal()) {
            // O portal XDG permite escolher uma janela no diálogo interativo nativo.
            const PlatformCaptureResult r = PlatformCapture::capturePortal(true);
            CaptureOutcome outcome;
            outcome.success = r.success;
            outcome.cancelled = r.cancelled;
            outcome.message = r.error;
            outcome.image = r.image;
            outcome.description = I18n::text("msg.windowLabel");
            return outcome;
        }
        if (backend() == CaptureBackendKind::MacOs) {
            const PlatformCaptureResult r = PlatformCapture::captureMacWindow(true, options.windowId.value_or(-1), options.includeCursor);
            CaptureOutcome outcome;
            outcome.success = r.success;
            outcome.cancelled = r.cancelled;
            outcome.message = r.error;
            outcome.image = r.image;
            outcome.description = I18n::text("msg.windowLabel");
            return outcome;
        }
        if (backend() == CaptureBackendKind::Windows) {
            const PlatformCaptureResult r = PlatformCapture::captureWindowsActiveWindow(options.includeCursor);
            CaptureOutcome outcome;
            outcome.success = r.success;
            outcome.cancelled = r.cancelled;
            outcome.message = r.error;
            outcome.image = r.image;
            outcome.description = I18n::text("msg.windowLabel");
            return outcome;
        }
        // X11 / wlroots sem niri: janela focada (Hyprland/Sway) ou região selecionada.
        QRect rect;
        if (options.windowId.has_value()) {
            rect = options.region.value_or(QRect());
        } else {
            const DesktopKind kind = DesktopEnvironment::detectKind();
            if (kind == DesktopKind::Hyprland) {
                rect = CompositorClient::hyprlandActiveWindowRect();
            } else if (kind == DesktopKind::Sway) {
                rect = CompositorClient::swayFocusedWindowRect();
            }
            if (rect.isEmpty()) {
                const CaptureOutcome selection = runInteractiveSelection(false);
                if (!selection.success) {
                    return selection;
                }
                const std::optional<QRect> parsed = SelectionParsing::parseRegion(selection.message);
                if (!parsed.has_value()) {
                    CaptureOutcome outcome;
                    outcome.message = I18n::text("msg.cannotParseRegion");
                    return outcome;
                }
                rect = parsed.value();
            }
        }
        if (rect.isEmpty()) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.invalidWindowId");
            return outcome;
        }
        const QImage image = grabRegionWithActiveBackend(rect, options.includeCursor);
        if (image.isNull()) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.grimNoImage");
            return outcome;
        }
        CaptureOutcome outcome;
        outcome.success = true;
        outcome.image = image;
        outcome.description = I18n::text("msg.windowLabel");
        return outcome;
    }

    int windowId = -1;
    if (options.windowId.has_value()) {
        windowId = options.windowId.value();
    } else {
        if (m_niriClient == nullptr) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.niriNotInitialized");
            return outcome;
        }
        QString error;
        const std::optional<NiriWindowInfo> window = m_niriClient->pickWindow(&error);
        if (!window.has_value()) {
            if (looksCancelled(error)) {
                return cancelledOutcome();
            }
            CaptureOutcome outcome;
            outcome.message = error;
            return outcome;
        }
        windowId = window->id;
    }

    if (windowId < 0) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.invalidWindowId");
        return outcome;
    }
    if (m_niriClient == nullptr) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.niriNotInitialized");
        return outcome;
    }

    QString error;
    const std::optional<QImage> image = m_niriClient->screenshotWindow(windowId, &error);
    if (!image.has_value()) {
        if (looksCancelled(error)) {
            return cancelledOutcome();
        }
        CaptureOutcome outcome;
        outcome.message = error;
        return outcome;
    }

    CaptureOutcome outcome;
    outcome.success = true;
    outcome.image = image.value();
    outcome.description = I18n::text("msg.windowFallback").arg(windowId);
    return outcome;
}

CaptureOutcome CaptureService::captureMonitor(const CaptureOptions& options) const
{
    QString outputName;
    std::optional<QRect> selectedGeometry;

    if (options.outputName.has_value()) {
        outputName = options.outputName->trimmed();
        if (outputName.isEmpty() || outputName.startsWith(QLatin1Char('-'))) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.invalidMonitorName");
            return outcome;
        }
    } else {
        if (!usesWlrGrim() || ProcessRunner::findExecutable(QStringLiteral("slurp")).isEmpty()) {
            QString error;
            const std::optional<QString> focused = focusedOutputForCurrentSession(&error);
            if (focused.has_value() && !focused->isEmpty()) {
                CaptureOptions focusedOptions = options;
                focusedOptions.outputName = focused.value();
                return captureScreen(focusedOptions);
            }
            if (usesPortal()) {
                return captureScreen(options);
            }
            const PlatformCaptureResult r = PlatformCapture::grabScreenAtCursor();
            CaptureOutcome outcome;
            outcome.success = r.success;
            outcome.message = r.error;
            outcome.image = r.image;
            outcome.description = I18n::text("common.monitorLabel");
            return outcome;
        }
        CaptureOutcome selection = runInteractiveSelection(true);
        if (!selection.success) {
            return selection;
        }
        const std::optional<SelectionParsing::OutputSelection> parsed = SelectionParsing::parseOutput(selection.message);
        if (!parsed.has_value()) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.cannotParseMonitorSelection");
            return outcome;
        }
        outputName = parsed->outputName;
        if (outputName.startsWith(QLatin1Char('-'))) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.invalidMonitorName");
            return outcome;
        }
        selectedGeometry = parsed->geometry;
    }

    if (!usesWlrGrim() && !outputName.isEmpty()) {
        const PlatformCaptureResult r = PlatformCapture::grabScreenByName(outputName);
        CaptureOutcome outcome;
        outcome.success = r.success;
        outcome.message = r.error;
        outcome.image = r.image;
        outcome.description = QStringLiteral("Monitor %1").arg(outputName);
        return outcome;
    }

    QStringList arguments;
    if (options.includeCursor) {
        arguments.append(QStringLiteral("-c"));
    }
    if (!outputName.isEmpty()) {
        arguments.append(QStringLiteral("-o"));
        arguments.append(outputName);
    } else if (selectedGeometry.has_value()) {
        const QRect geometry = selectedGeometry.value();
        arguments.append(QStringLiteral("-g"));
        arguments.append(QStringLiteral("%1,%2 %3x%4")
                             .arg(geometry.x())
                             .arg(geometry.y())
                             .arg(geometry.width())
                             .arg(geometry.height()));
    } else {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.cannotIdentifyMonitor");
        return outcome;
    }

    return captureWithGrim(arguments, outputName.isEmpty() ? I18n::text("common.monitorLabel") : QStringLiteral("Monitor %1").arg(outputName));
}

CaptureOutcome CaptureService::captureScreen(const CaptureOptions& options) const
{
    if (!usesWlrGrim()) {
        PlatformCaptureResult r;
        if (options.outputName.has_value() && !options.outputName->trimmed().isEmpty()) {
            r = PlatformCapture::grabScreenByName(options.outputName.value());
        } else {
            r = PlatformCapture::grabScreenAtCursor();
        }
        CaptureOutcome outcome;
        outcome.success = r.success;
        outcome.message = r.error;
        outcome.image = r.image;
        outcome.description = I18n::text("capture.screen");
        return outcome;
    }
    QString outputName;
    if (options.outputName.has_value()) {
        outputName = options.outputName->trimmed();
        if (outputName.startsWith(QLatin1Char('-'))) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.invalidMonitorName");
            return outcome;
        }
    }
    if (outputName.isEmpty()) {
        if (m_niriClient == nullptr) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.niriNotInitialized");
            return outcome;
        }
        QString error;
        const std::optional<QString> focusedOutput = m_niriClient->focusedOutputName(&error);
        if (!focusedOutput.has_value()) {
            CaptureOutcome outcome;
            outcome.message = error;
            return outcome;
        }
        outputName = focusedOutput.value();
    }

    QStringList arguments;
    if (options.includeCursor) {
        arguments.append(QStringLiteral("-c"));
    }
    arguments.append(QStringLiteral("-o"));
    arguments.append(outputName);
    return captureWithGrim(arguments, I18n::text("msg.screenFallback").arg(outputName));
}

CaptureOutcome CaptureService::captureFull(const CaptureOptions& options) const
{
    if (!usesWlrGrim()) {
        PlatformCaptureResult r;
        if (usesPortal()) {
            r = PlatformCapture::capturePortal(false);
        } else if (backend() == CaptureBackendKind::MacOs) {
            r = PlatformCapture::captureMac(false, QRect(), options.includeCursor);
        } else if (backend() == CaptureBackendKind::Windows) {
            r = PlatformCapture::captureWindows(false, QRect(), options.includeCursor);
        } else {
            r = PlatformCapture::grabVirtualDesktop();
        }
        CaptureOutcome outcome;
        outcome.success = r.success;
        outcome.cancelled = r.cancelled;
        outcome.message = r.error;
        outcome.image = r.image;
        outcome.description = I18n::text("msg.allScreensLabel");
        return outcome;
    }
    QStringList arguments;
    if (options.includeCursor) {
        arguments.append(QStringLiteral("-c"));
    }
    return captureWithGrim(arguments, I18n::text("msg.allScreensLabel"));
}

CaptureOutcome CaptureService::runInteractiveSelection(bool selectOutput) const
{
    if (!usesWlrGrim() && (usesPortal() || isMacOrWindows())) {
        CaptureOutcome out;
        out.message = I18n::text("msg.slurpNotFound");
        return out;
    }
    const QString slurp = ProcessRunner::findExecutable(QStringLiteral("slurp"));
    if (slurp.isEmpty()) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.slurpNotFound");
        return outcome;
    }

    QStringList arguments = {
        QStringLiteral("-d"),
        QStringLiteral("-b"), QStringLiteral("#00000033"),
        QStringLiteral("-c"), QStringLiteral("#ffffff"),
        QStringLiteral("-s"), QStringLiteral("#20d6a433"),
        QStringLiteral("-w"), QStringLiteral("2"),
    };

    if (selectOutput) {
        arguments << QStringLiteral("-o") << QStringLiteral("-r")
                  << QStringLiteral("-f") << QStringLiteral("%l|%x,%y %wx%h");
    } else {
        arguments << QStringLiteral("-f") << QStringLiteral("%x,%y %wx%h");
    }

    const ProcessResult process = ProcessRunner::runWithNullStandardInput(slurp, arguments, -1);
    if (!process.started || !process.finished || process.timedOut || !process.errorMessage.isEmpty()) {
        CaptureOutcome outcome;
        outcome.message = processFailure(process, QStringLiteral("slurp"));
        return outcome;
    }

    const QString selected = QString::fromUtf8(process.standardOutput).trimmed();
    if (process.exitCode != 0) {
        if (selected.isEmpty()) {
            return cancelledOutcome();
        }
        CaptureOutcome outcome;
        outcome.message = processFailure(process, QStringLiteral("slurp"));
        return outcome;
    }
    if (selected.isEmpty()) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.noSelectionFromSlurp");
        return outcome;
    }

    CaptureOutcome outcome;
    outcome.success = true;
    outcome.message = selected;
    return outcome;
}

CaptureOutcome CaptureService::captureWithGrim(const QStringList& arguments, const QString& description) const
{
    const QString grim = ProcessRunner::findExecutable(QStringLiteral("grim"));
    if (grim.isEmpty()) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.grimNotFound");
        return outcome;
    }

    QTemporaryDir temporaryDirectory;
    if (!temporaryDirectory.isValid()) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.cannotCreateTempDir");
        return outcome;
    }

    const QString outputPath = temporaryDirectory.filePath(QStringLiteral("capture.png"));
    QStringList finalArguments = arguments;
    finalArguments.append(outputPath);

    const ProcessResult process = ProcessRunner::run(grim, finalArguments, 20000);
    if (!process.succeeded()) {
        CaptureOutcome outcome;
        outcome.message = processFailure(process, QStringLiteral("grim"));
        return outcome;
    }

    QImage image;
    if (!image.load(outputPath)) {
        CaptureOutcome outcome;
        outcome.message = I18n::text("msg.grimNoImage");
        return outcome;
    }

    CaptureOutcome outcome;
    outcome.success = true;
    outcome.image = image;
    outcome.description = description;
    return outcome;
}

CaptureOutcome CaptureService::captureFrozenScreen(bool includeCursor, const QString& outputName) const
{
    if (!usesWlrGrim()) {
        PlatformCaptureResult r;
        if (usesPortal()) {
            r = PlatformCapture::capturePortal(false, 6000);
        } else if (backend() == CaptureBackendKind::MacOs) {
            r = PlatformCapture::captureMac(false, QRect(), includeCursor);
        } else if (backend() == CaptureBackendKind::Windows) {
            r = PlatformCapture::captureWindows(false, QRect(), includeCursor);
        } else {
            r = PlatformCapture::grabScreenByName(outputName);
        }
        CaptureOutcome outcome;
        outcome.success = r.success;
        outcome.cancelled = r.cancelled;
        outcome.message = r.error;
        outcome.image = r.image;
        outcome.description = I18n::text("capture.captured");
        return outcome;
    }
    CaptureOutcome outcome;
    QString targetOutput = outputName.trimmed();
    if (targetOutput.isEmpty() && m_niriClient != nullptr) {
        QString err;
        targetOutput = m_niriClient->focusedOutputName(&err).value_or(QString());
    }
    QStringList args;
    if (includeCursor) args << QStringLiteral("-c");
    if (!targetOutput.isEmpty()) args << QStringLiteral("-o") << targetOutput;
    args << QStringLiteral("-");
    const ProcessResult res = ProcessRunner::run(QStringLiteral("grim"), args, 6000);
    if (!res.succeeded()) {
        outcome.message = processFailure(res, QStringLiteral("grim"));
        return outcome;
    }
    if (!outcome.image.loadFromData(res.standardOutput, "PNG") || outcome.image.isNull()) {
        outcome.message = I18n::text("msg.grimNoImage");
        return outcome;
    }
    outcome.success = true;
    outcome.description = I18n::text("capture.captured");
    return outcome;
}

CaptureOutcome CaptureService::captureScrollingRegion(bool includeCursor, const std::function<bool()>& shouldCancel) const
{
    CaptureOutcome outcome;
    // 1. Região via slurp (ou região passada se existir — mantém interação simples)
    const CaptureOutcome selection = runInteractiveSelection(false);
    if (!selection.success) {
        return selection;
    }
    const std::optional<QRect> region = SelectionParsing::parseRegion(selection.message);
    if (!region.has_value() || region->isEmpty()) {
        outcome.message = I18n::text("msg.regionInvalidDetail");
        return outcome;
    }

    // 2. Captura quadros imediatamente após a seleção (sem overlay cobrindo a tela)
    ScrollCaptureOptions scrollOptions;
    scrollOptions.region = region.value();
    scrollOptions.includeCursor = includeCursor;
    ScrollCaptureSession session(scrollOptions);

    // Pequena folga para a janela do slurp desaparecer totalmente antes do 1º frame
    QThread::msleep(180);

    // Esc cancela via checagem de QCoreApplication (atalho local simples via bool externo)
    QImage stitched = session.run(
        [this, region, includeCursor]() { return grabRectangle(region.value(), includeCursor); },
        ScrollCaptureSession::TickHook(),
        ScrollCaptureSession::ClockNowMs(),
        shouldCancel);

    if (stitched.isNull()) {
        outcome.message = I18n::text("msg.grimNoImage");
        return outcome;
    }
    outcome.success = true;
    outcome.image = stitched;
    outcome.description = QStringLiteral("Captura de rolagem %1×%2 px").arg(stitched.width()).arg(stitched.height());
    return outcome;
}
