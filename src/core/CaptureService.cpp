#include "core/CaptureService.h"
#include "core/I18n.h"

#include "core/ProcessRunner.h"
#include "core/ScrollCaptureSession.h"

#include <QRegularExpression>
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

CaptureService::CaptureService(const NiriClient* niriClient)
    : m_niriClient(niriClient)
{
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
    if (m_niriClient != nullptr && m_niriClient->isAvailable()) {
        QString error;
        const std::optional<QString> focusedOutput = m_niriClient->focusedOutputName(&error);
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
    return captureFull(options);
}

CaptureOutcome CaptureService::captureRegion(const CaptureOptions& options) const
{
    if (options.region.has_value()) {
        if (options.region->width() <= 0 || options.region->height() <= 0) {
            CaptureOutcome outcome;
            outcome.message = I18n::text("msg.regionInvalidDetail");
            return outcome;
        }
        const QRect region = options.region.value();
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
    QStringList arguments;
    if (options.includeCursor) {
        arguments.append(QStringLiteral("-c"));
    }
    return captureWithGrim(arguments, I18n::text("msg.allScreensLabel"));
}

CaptureOutcome CaptureService::runInteractiveSelection(bool selectOutput) const
{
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

CaptureOutcome CaptureService::captureFrozenScreen(bool includeCursor, const QString& outputName) const
{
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
        [region, includeCursor]() { return grabRectangleWithGrim(region.value(), includeCursor); },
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
