#pragma once

#include <QImage>
#include <QRect>
#include <QString>

#include <functional>

// Captura de rolagem assistida: amostra a região, costura as transições visíveis sem duplicatas
// e encerra quando o scroll para por `idleAfterMovementMs` (após ter movido) ou após `maxDurationMs`.
struct ScrollCaptureOptions {
    QRect region;
    bool includeCursor = false;
    int pollIntervalMs = 110;
    int settleStableSamples = 2;       // amostras iguais seguidas para confirmar estabilização de frame
    int idleAfterMovementMs = 2600;    // tempo sem mudança após rolagem para concluir
    int initialScrollTimeoutMs = 8000; // tempo máximo aguardando o primeiro scroll
    int maxDurationMs = 90000;         // teto total de duração
    int maxHeightPixels = 32000;       // limite de altura do resultado
};

class ScrollCaptureSession {
public:
    using FrameGrabber = std::function<QImage()>;
    using TickHook = std::function<void()>;       // executado entre amostras (ex.: sleep ou auto-scroll)
    using ClockNowMs = std::function<qint64()>;   // relógio monotônico injetável para testes

    explicit ScrollCaptureSession(ScrollCaptureOptions options);

    QImage run(const FrameGrabber& grabFrame, const TickHook& betweenTicks = TickHook(),
               const ClockNowMs& clockNow = ClockNowMs(), const std::function<bool()>& shouldCancel = std::function<bool()>()) const;

    static QImage grabRegionWithGrim(const QRect& region, bool includeCursor = false);
    static double meanAbsDiff(const QImage& a, const QImage& b);

private:
    ScrollCaptureOptions m_options;
};
