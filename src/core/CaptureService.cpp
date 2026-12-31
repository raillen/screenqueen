#include "core/CaptureService.h"

#include "core/ProcessRunner.h"

#include <QRegularExpression>
#include <QTemporaryDir>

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
        return QStringLiteral("%1 falhou (código %2).").arg(action).arg(result.exitCode);
    }
    return QStringLiteral("%1 falhou: %2").arg(action, detail);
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
    }
    return QStringLiteral("region");
}

QString captureModeDescription(CaptureMode mode)
{
    switch (mode) {
    case CaptureMode::Region:
        return QStringLiteral("Selecionar uma região");
    case CaptureMode::Window:
        return QStringLiteral("Selecionar uma janela");
    case CaptureMode::Monitor:
        return QStringLiteral("Selecionar um monitor");
    case CaptureMode::Screen:
        return QStringLiteral("Capturar a tela focada");
    case CaptureMode::Full:
        return QStringLiteral("Capturar todas as telas");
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
                ? QStringLiteral("Não foi possível identificar a tela focada no niri.")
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
            outcome.message = QStringLiteral("A região informada é inválida.");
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
        return captureWithGrim(arguments, QStringLiteral("Região %1 × %2").arg(region.width()).arg(region.height()));
    }

    CaptureOutcome selection = runInteractiveSelection(false);
    if (!selection.success) {
        return selection;
    }

    const std::optional<QRect> parsed = SelectionParsing::parseRegion(selection.message);
    if (!parsed.has_value()) {
        CaptureOutcome outcome;
        outcome.message = QStringLiteral("Não foi possível interpretar a região selecionada.");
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
    return captureWithGrim(arguments, QStringLiteral("Região %1 × %2").arg(region.width()).arg(region.height()));
}

CaptureOutcome CaptureService::captureWindow(const CaptureOptions& options) const
{
    int windowId = -1;
    if (options.windowId.has_value()) {
        windowId = options.windowId.value();
    } else {
        if (m_niriClient == nullptr) {
            CaptureOutcome outcome;
            outcome.message = QStringLiteral("Integração com o niri não inicializada.");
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
        outcome.message = QStringLiteral("Id de janela inválido.");
        return outcome;
    }
    if (m_niriClient == nullptr) {
        CaptureOutcome outcome;
        outcome.message = QStringLiteral("Integração com o niri não inicializada.");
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
    outcome.description = QStringLiteral("Janela %1").arg(windowId);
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
            outcome.message = QStringLiteral("Nome de monitor inválido.");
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
            outcome.message = QStringLiteral("Não foi possível interpretar a seleção do monitor.");
            return outcome;
        }
        outputName = parsed->outputName;
        if (outputName.startsWith(QLatin1Char('-'))) {
            CaptureOutcome outcome;
            outcome.message = QStringLiteral("Nome de monitor inválido.");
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
        outcome.message = QStringLiteral("Não foi possível identificar o monitor selecionado.");
        return outcome;
    }

    return captureWithGrim(arguments, outputName.isEmpty() ? QStringLiteral("Monitor") : QStringLiteral("Monitor %1").arg(outputName));
}

CaptureOutcome CaptureService::captureScreen(const CaptureOptions& options) const
{
    QString outputName;
    if (options.outputName.has_value()) {
        outputName = options.outputName->trimmed();
        if (outputName.startsWith(QLatin1Char('-'))) {
            CaptureOutcome outcome;
            outcome.message = QStringLiteral("Nome de monitor inválido.");
            return outcome;
        }
    }
    if (outputName.isEmpty()) {
        if (m_niriClient == nullptr) {
            CaptureOutcome outcome;
            outcome.message = QStringLiteral("Integração com o niri não inicializada.");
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
    return captureWithGrim(arguments, QStringLiteral("Tela %1").arg(outputName));
}

CaptureOutcome CaptureService::captureFull(const CaptureOptions& options) const
{
    QStringList arguments;
    if (options.includeCursor) {
        arguments.append(QStringLiteral("-c"));
    }
    return captureWithGrim(arguments, QStringLiteral("Todas as telas"));
}

CaptureOutcome CaptureService::runInteractiveSelection(bool selectOutput) const
{
    const QString slurp = ProcessRunner::findExecutable(QStringLiteral("slurp"));
    if (slurp.isEmpty()) {
        CaptureOutcome outcome;
        outcome.message = QStringLiteral("O seletor slurp não foi encontrado. Instale o pacote slurp.");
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
        outcome.message = QStringLiteral("Nenhuma seleção foi recebida do slurp.");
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
        outcome.message = QStringLiteral("O capturador grim não foi encontrado. Instale o pacote grim.");
        return outcome;
    }

    QTemporaryDir temporaryDirectory;
    if (!temporaryDirectory.isValid()) {
        CaptureOutcome outcome;
        outcome.message = QStringLiteral("Não foi possível criar um diretório temporário.");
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
        outcome.message = QStringLiteral("O grim não produziu uma imagem legível.");
        return outcome;
    }

    CaptureOutcome outcome;
    outcome.success = true;
    outcome.image = image;
    outcome.description = description;
    return outcome;
}
