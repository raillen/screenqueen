#pragma once

#include "core/NiriClient.h"
#include "core/DesktopEnvironment.h"

#include <QImage>
#include <QRect>
#include <QString>

#include <functional>
#include <optional>

enum class CaptureMode {
    Region,
    Window,
    Monitor,
    Screen,
    Full,
    Scrolling,
    Freeze,
};

QString captureModeName(CaptureMode mode);
QString captureModeDescription(CaptureMode mode);
std::optional<CaptureMode> captureModeFromName(const QString& name);

namespace SelectionParsing {

struct OutputSelection {
    QString outputName;
    QRect geometry;
};

std::optional<QRect> parseRegion(const QString& text);
std::optional<OutputSelection> parseOutput(const QString& text);

} // namespace SelectionParsing

struct CaptureOptions {
    CaptureMode mode = CaptureMode::Region;
    std::optional<QRect> region;
    std::optional<QString> outputName;
    std::optional<int> windowId;
    bool includeCursor = false;
};

struct CaptureOutcome {
    bool success = false;
    bool cancelled = false;
    QString message;
    QImage image;
    QString description;
};

class CaptureService {
public:
    explicit CaptureService(const NiriClient* niriClient, CaptureBackendKind backendOverride = CaptureBackendKind::Auto);

    CaptureBackendKind backend() const;

    CaptureOutcome capture(const CaptureOptions& options) const;
    CaptureOutcome captureFocusedOrFullScreen(bool includeCursor) const;

    // Congela o monitor focado imediatamente com grim (preserva menus suspensos e tooltips abertos).
    CaptureOutcome captureFrozenScreen(bool includeCursor, const QString& outputName = QString()) const;

    // Seleciona a área de rolagem via slurp e captura em laço até parar de rolar (constrói imagem longa).
    CaptureOutcome captureScrollingRegion(bool includeCursor, const std::function<bool()>& shouldCancel = std::function<bool()>()) const;

    // Captura retangular direta (usa grim em wlroots e o backend ativo nas demais DEs).
    static QImage grabRectangle(const QRect& region, bool includeCursor = false, CaptureBackendKind backendKind = CaptureBackendKind::Auto);
    static QImage grabRectangleWithGrim(const QRect& region, bool includeCursor = false);

private:
    CaptureOutcome captureRegion(const CaptureOptions& options) const;
    CaptureOutcome captureWindow(const CaptureOptions& options) const;
    CaptureOutcome captureMonitor(const CaptureOptions& options) const;
    CaptureOutcome captureScreen(const CaptureOptions& options) const;
    CaptureOutcome captureFull(const CaptureOptions& options) const;

    CaptureOutcome runInteractiveSelection(bool selectOutput) const;
    CaptureOutcome captureWithGrim(const QStringList& arguments, const QString& description) const;

    bool usesWlrGrim() const;
    bool usesPortal() const;
    bool isMacOrWindows() const;
    std::optional<QString> focusedOutputForCurrentSession(QString* errorMessage) const;
    QImage grabRegionWithActiveBackend(const QRect& region, bool includeCursor) const;

    const NiriClient* m_niriClient;
    CaptureBackendKind m_backendOverride = CaptureBackendKind::Auto;
};
