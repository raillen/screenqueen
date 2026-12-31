#include "core/ScrollCaptureSession.h"

#include "core/ProcessRunner.h"
#include "core/ScrollStitcher.h"

#include <QElapsedTimer>
#include <QThread>

namespace {

qint64 defaultClockNowMs()
{
    static QElapsedTimer globalTimer;
    static bool initialized = false;
    if (!initialized) {
        globalTimer.start();
        initialized = true;
    }
    return globalTimer.elapsed();
}

} // namespace

ScrollCaptureSession::ScrollCaptureSession(ScrollCaptureOptions options)
    : m_options(options)
{
}

double ScrollCaptureSession::meanAbsDiff(const QImage& a, const QImage& b)
{
    if (a.isNull() || b.isNull() || a.size() != b.size()) {
        return 255.0;
    }
    const QImage ac = a.convertToFormat(QImage::Format_RGB32);
    const QImage bc = b.convertToFormat(QImage::Format_RGB32);
    long long diff = 0;
    int count = 0;
    const int stepX = std::max(1, ac.width() / 180);
    for (int y = 0; y < ac.height(); y += 4) {
        const QRgb* rowA = reinterpret_cast<const QRgb*>(ac.constScanLine(y));
        const QRgb* rowB = reinterpret_cast<const QRgb*>(bc.constScanLine(y));
        for (int x = 0; x < ac.width(); x += stepX) {
            diff += qAbs(qRed(rowA[x]) - qRed(rowB[x]))
                  + qAbs(qGreen(rowA[x]) - qGreen(rowB[x]))
                  + qAbs(qBlue(rowA[x]) - qBlue(rowB[x]));
            count += 3;
        }
    }
    return count > 0 ? static_cast<double>(diff) / count : 255.0;
}

QImage ScrollCaptureSession::grabRegionWithGrim(const QRect& region, bool includeCursor)
{
    if (region.width() <= 0 || region.height() <= 0) {
        return QImage();
    }
    QStringList args;
    args << QStringLiteral("-g")
         << QStringLiteral("%1,%2 %3x%4").arg(region.x()).arg(region.y()).arg(region.width()).arg(region.height());
    if (includeCursor) {
        args.prepend(QStringLiteral("-c"));
    }
    args << QStringLiteral("-");
    const ProcessResult res = ProcessRunner::run(QStringLiteral("grim"), args, 5000);
    if (!res.succeeded() || res.standardOutput.isEmpty()) {
        return QImage();
    }
    QImage image;
    image.loadFromData(res.standardOutput, "PNG");
    return image;
}

QImage ScrollCaptureSession::run(const FrameGrabber& grabFrame, const TickHook& betweenTicks,
                                 const ClockNowMs& clockNow, const std::function<bool()>& shouldCancel) const
{
    const ClockNowMs nowFn = clockNow ? clockNow : ClockNowMs(defaultClockNowMs);
    QImage stitched;
    if (!grabFrame || m_options.region.isEmpty()) {
        return stitched;
    }
    stitched = grabFrame();
    if (stitched.isNull()) {
        return QImage();
    }
    QImage lastSample = stitched;

    const qint64 startedAt = nowFn();
    qint64 lastMovementAt = startedAt;
    bool hasUnappendedFrame = false;
    bool everAppended = false;
    int stableSamples = 0;
    int consecutiveNoGrowthSettles = 0;

    while (nowFn() - startedAt < m_options.maxDurationMs) {
        if (shouldCancel && shouldCancel()) {
            break;
        }
        if (betweenTicks) {
            betweenTicks();
        } else {
            QThread::msleep(static_cast<unsigned long>(std::max(20, m_options.pollIntervalMs)));
        }

        QImage frame = grabFrame();
        if (frame.isNull() || frame.width() != stitched.width()) {
            continue;
        }

        const double delta = meanAbsDiff(frame, lastSample);
        lastSample = frame;

        if (delta > 1.5) {
            stableSamples = 0;
            lastMovementAt = nowFn();
            hasUnappendedFrame = true;
            continue;
        }

        ++stableSamples;
        if (stableSamples >= m_options.settleStableSamples && hasUnappendedFrame) {
            hasUnappendedFrame = false;
            const int beforeHeight = stitched.height();
            ScrollStitcher::appendStitched(frame, &stitched);
            lastMovementAt = nowFn(); // a costura também é progresso válido
            if (stitched.height() == beforeHeight) {
                ++consecutiveNoGrowthSettles;
                if (everAppended && consecutiveNoGrowthSettles >= 3) {
                    break; // chegou ao fim da página
                }
            } else {
                everAppended = true;
                consecutiveNoGrowthSettles = 0;
            }
            if (stitched.height() >= m_options.maxHeightPixels) {
                break;
            }
        }

        const qint64 sinceMovement = nowFn() - lastMovementAt;
        const int timeoutMs = everAppended ? m_options.idleAfterMovementMs : m_options.initialScrollTimeoutMs;
        if (!hasUnappendedFrame && sinceMovement >= timeoutMs) {
            break;
        }
    }
    return stitched;
}
