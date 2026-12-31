#include "core/ScrollStitcher.h"
#include "core/I18n.h"

#include <QtGlobal>
#include <QPainter>
#include <cmath>

namespace {

constexpr int kSampleStep = 3; // amostragem em grade para manter comparação barata e estável

long long pixelDistanceSq(const QRgb a, const QRgb b)
{
    const long long dr = qRed(a) - qRed(b);
    const long long dg = qGreen(a) - qGreen(b);
    const long long db = qBlue(a) - qBlue(b);
    return dr * dr + dg * dg + db * db;
}

double compareStrips(const QImage& bottomStrip, const QImage& topStrip)
{
    const int width = std::min(bottomStrip.width(), topStrip.width());
    const int height = std::min(bottomStrip.height(), topStrip.height());
    if (width < 8 || height < 4) {
        return 1e18;
    }
    const int marginX = width / 8; // ignora barras de scroll/scrollbar nas laterais
    long long total = 0;
    int samples = 0;
    for (int y = 0; y < height; y += kSampleStep) {
        const QRgb* rowA = reinterpret_cast<const QRgb*>(bottomStrip.constScanLine(y));
        const QRgb* rowB = reinterpret_cast<const QRgb*>(topStrip.constScanLine(y));
        for (int x = marginX; x < width - marginX; x += kSampleStep) {
            total += pixelDistanceSq(rowA[x], rowB[x]);
            ++samples;
        }
    }
    if (samples == 0) {
        return 1e18;
    }
    // Normaliza para escala aproximada 0..255 (média de erro por canal)
    return std::sqrt(static_cast<double>(total) / (3.0 * samples));
}

} // namespace

namespace ScrollStitcher {

StitchMatch matchOverlap(const QImage& accumulated, const QImage& nextFrame, int minOverlap, int searchBand)
{
    StitchMatch match;
    if (accumulated.isNull() || nextFrame.isNull() || accumulated.width() != nextFrame.width()) {
        return match;
    }

    const QImage acc = accumulated.convertToFormat(QImage::Format_RGB32);
    const QImage nxt = nextFrame.convertToFormat(QImage::Format_RGB32);

    // 1. Verifica se o quadro novo é idêntico ao anterior (página chegou ao fim ou ainda carregando)
    const int frameHeight = std::min(acc.height(), nxt.height());
    if (compareStrips(acc.copy(0, acc.height() - frameHeight, acc.width(), frameHeight), nxt.copy(0, 0, nxt.width(), frameHeight)) < 1.5) {
        match.reachedBottom = true;
        match.overlapPixels = nxt.height();
        match.score = 0.0;
        return match;
    }

    const int maxOverlap = std::min(nxt.height() - 8, searchBand > 0 ? searchBand : static_cast<int>(nxt.height() * 0.85));
    const int lowerBound = std::max(8, minOverlap);

    // 1) Encontra o menor erro absoluto e 2) escolhe a MAIOR sobreposição com erro próximo desse mínimo.
    // Isso evita casar duas linhas diferentes quando uma página tem linhas visualmente parecidas.
    QVector<QPair<int, double>> candidates;
    double minScore = 1e18;
    for (int overlap = maxOverlap; overlap >= lowerBound; overlap -= 2) {
        const QImage tailStrip = acc.copy(0, acc.height() - overlap, acc.width(), overlap);
        const QImage headStrip = nxt.copy(0, 0, nxt.width(), overlap);
        const double score = compareStrips(tailStrip, headStrip);
        candidates.append({overlap, score});
        if (score < minScore) {
            minScore = score;
        }
    }

    int bestOverlap = 0;
    double bestScore = minScore;
    for (const auto& candidate : candidates) {
        if (candidate.second <= minScore + 0.5 && candidate.second < 6.0) {
            bestOverlap = candidate.first;
            bestScore = candidate.second;
            break; // candidates já está ordenado do maior overlap para o menor
        }
    }

    if (bestOverlap >= lowerBound) {
        match.overlapPixels = bestOverlap;
        match.score = bestScore;
    } else {
        // Fallback conservador: não inventa sobreposição falsa; apenas anexa sem sobrepor
        match.overlapPixels = 0;
        match.score = bestScore;
    }
    return match;
}

bool appendStitched(const QImage& nextFrame, QImage* accumulated, QString* errorMessage)
{
    if (nextFrame.isNull() || accumulated == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Empty frame provided to stitcher.");
        }
        return false;
    }
    if (accumulated->isNull()) {
        *accumulated = nextFrame.copy();
        return true;
    }
    if (accumulated->width() != nextFrame.width()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Frame width %1 does not match accumulated width %2")
                                .arg(nextFrame.width()).arg(accumulated->width());
        }
        return false;
    }

    const StitchMatch match = matchOverlap(*accumulated, nextFrame);
    if (match.reachedBottom) {
        return true;
    }
    const int overlap = std::min(match.overlapPixels, std::max(0, nextFrame.height() - 8));
    const QImage strip = nextFrame.copy(0, overlap, nextFrame.width(), nextFrame.height() - overlap);
    const int newHeight = accumulated->height() + strip.height();
    QImage combined(accumulated->width(), newHeight, QImage::Format_RGB32);
    QPainter painter(&combined);
    painter.drawImage(0, 0, *accumulated);
    painter.drawImage(0, accumulated->height(), strip);
    painter.end();
    *accumulated = combined;
    return true;
}

} // namespace ScrollStitcher
