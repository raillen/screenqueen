#include "core/ImageStyling.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

bool ColorAdjustment::isIdentity() const
{
    return qAbs(exposure) < 0.001 && qAbs(contrast) < 0.001 && qAbs(saturation) < 0.001
        && qAbs(sharpness) < 0.001 && temperature == 0;
}

QJsonObject ColorAdjustment::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("exposure"), exposure);
    obj.insert(QStringLiteral("contrast"), contrast);
    obj.insert(QStringLiteral("saturation"), saturation);
    obj.insert(QStringLiteral("sharpness"), sharpness);
    obj.insert(QStringLiteral("temperature"), temperature);
    return obj;
}

ColorAdjustment ColorAdjustment::fromJson(const QJsonObject& object)
{
    ColorAdjustment adj;
    adj.exposure = std::clamp(object.value(QStringLiteral("exposure")).toDouble(0.0), -1.0, 1.0);
    adj.contrast = std::clamp(object.value(QStringLiteral("contrast")).toDouble(0.0), -1.0, 1.0);
    adj.saturation = std::clamp(object.value(QStringLiteral("saturation")).toDouble(0.0), -1.0, 1.0);
    adj.sharpness = std::clamp(object.value(QStringLiteral("sharpness")).toDouble(0.0), 0.0, 1.0);
    adj.temperature = qBound(-100, object.value(QStringLiteral("temperature")).toInt(0), 100);
    return adj;
}

QImage applyColorAdjustment(const QImage& source, const ColorAdjustment& adjustment)
{
    if (source.isNull() || adjustment.isIdentity()) {
        return source;
    }
    QImage result = source.convertToFormat(QImage::Format_ARGB32);

    // Prepara tabela de curva de exposição/contraste (evita powf por pixel em loops repetidos)
    const double gain = std::pow(2.0, adjustment.exposure);
    const double contrastFactor = (1.0 + adjustment.contrast * 0.8) / std::max(0.15, 1.0 - adjustment.contrast * 0.6);
    double lut[256];
    for (int i = 0; i < 256; ++i) {
        double v = (i / 255.0) * gain;
        v = (v - 0.5) * contrastFactor + 0.5;
        lut[i] = std::clamp(v, 0.0, 1.0) * 255.0;
    }

    const double satFactor = 1.0 + adjustment.saturation;
    const double tempShift = adjustment.temperature * 0.28; // unidades em 0..255

    for (int y = 0; y < result.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(result.scanLine(y));
        for (int x = 0; x < result.width(); ++x) {
            const QRgb px = row[x];
            const int alpha = qAlpha(px);
            double r = lut[qRed(px)];
            double g = lut[qGreen(px)];
            double b = lut[qBlue(px)];
            r = std::clamp(r + tempShift, 0.0, 255.0);
            b = std::clamp(b - tempShift, 0.0, 255.0);
            const double gray = 0.299 * r + 0.587 * g + 0.114 * b;
            r = std::clamp(gray + (r - gray) * satFactor, 0.0, 255.0);
            g = std::clamp(gray + (g - gray) * satFactor, 0.0, 255.0);
            b = std::clamp(gray + (b - gray) * satFactor, 0.0, 255.0);
            row[x] = qRgba(qRound(r), qRound(g), qRound(b), alpha);
        }
    }

    // Nitidez leve por máscara não-entorpecida (unsharp mask simples com vizinhança 3x3)
    if (adjustment.sharpness > 0.01) {
        const QImage blurredSource = result;
        const double amount = adjustment.sharpness * 1.4;
        for (int y = 1; y < result.height() - 1; ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(result.scanLine(y));
            // Máscara de nitidez 3x3 simples
            for (int x = 1; x < result.width() - 1; ++x) {
                int sr = 0, sg = 0, sb = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    const QRgb* brow = reinterpret_cast<const QRgb*>(blurredSource.constScanLine(y + dy));
                    for (int dx = -1; dx <= 1; ++dx) {
                        const QRgb p = brow[x + dx];
                        sr += qRed(p); sg += qGreen(p); sb += qBlue(p);
                    }
                }
                const QRgb orig = row[x];
                const double r = std::clamp(qRed(orig) + amount * (qRed(orig) - sr / 9.0), 0.0, 255.0);
                const double g = std::clamp(qGreen(orig) + amount * (qGreen(orig) - sg / 9.0), 0.0, 255.0);
                const double b = std::clamp(qBlue(orig) + amount * (qBlue(orig) - sb / 9.0), 0.0, 255.0);
                row[x] = qRgba(qRound(r), qRound(g), qRound(b), qAlpha(orig));
            }
        }
    }
    return result;
}

QJsonObject AestheticPreset::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("padding"), padding);
    obj.insert(QStringLiteral("backgroundTop"), backgroundTop.name(QColor::HexRgb));
    obj.insert(QStringLiteral("backgroundBottom"), backgroundBottom.name(QColor::HexRgb));
    obj.insert(QStringLiteral("gradientAngle"), gradientAngle);
    obj.insert(QStringLiteral("cornerRadius"), cornerRadius);
    obj.insert(QStringLiteral("shadowBlur"), shadowBlur);
    obj.insert(QStringLiteral("shadowOpacity"), shadowOpacity);
    obj.insert(QStringLiteral("windowChrome"), windowChrome);
    obj.insert(QStringLiteral("windowBorder"), windowBorder);
    return obj;
}

AestheticPreset AestheticPreset::fromJson(const QJsonObject& object)
{
    AestheticPreset preset;
    preset.id = object.value(QStringLiteral("id")).toString();
    preset.name = object.value(QStringLiteral("name")).toString();
    preset.padding = qBound(0, object.value(QStringLiteral("padding")).toInt(64), 300);
    preset.backgroundTop = QColor(object.value(QStringLiteral("backgroundTop")).toString(QStringLiteral("#1e293b")));
    preset.backgroundBottom = QColor(object.value(QStringLiteral("backgroundBottom")).toString(QStringLiteral("#0f172a")));
    preset.gradientAngle = object.value(QStringLiteral("gradientAngle")).toDouble(45.0);
    preset.cornerRadius = qBound(0, object.value(QStringLiteral("cornerRadius")).toInt(12), 80);
    preset.shadowBlur = qBound(0, object.value(QStringLiteral("shadowBlur")).toInt(36), 120);
    preset.shadowOpacity = std::clamp(object.value(QStringLiteral("shadowOpacity")).toDouble(0.45), 0.0, 1.0);
    preset.windowChrome = object.value(QStringLiteral("windowChrome")).toBool(false);
    preset.windowBorder = object.value(QStringLiteral("windowBorder")).toBool(true);
    return preset;
}

namespace AestheticRenderer {

QVector<AestheticPreset> builtInPresets()
{
    return {
        {QStringLiteral("none"), QStringLiteral("Original (sem fundo)"), 0, QColor("#000000"), QColor("#000000"), 0.0, 0, 0, 0.0, false, false},
        {QStringLiteral("clean-slate"), QStringLiteral("Clean Slate"), 72, QColor("#e2e8f0"), QColor("#cbd5e1"), 135.0, 14, 34, 0.28, true, true},
        {QStringLiteral("ocean-dusk"), QStringLiteral("Ocean Dusk"), 80, QColor("#38bdf8"), QColor("#4338ca"), 135.0, 16, 44, 0.48, true, true},
        {QStringLiteral("sunset-peach"), QStringLiteral("Sunset Peach"), 80, QColor("#fb7185"), QColor("#f59e0b"), 125.0, 16, 44, 0.42, false, true},
        {QStringLiteral("forest-mint"), QStringLiteral("Forest Mint"), 80, QColor("#34d399"), QColor("#0f766e"), 135.0, 16, 44, 0.45, true, true},
        {QStringLiteral("midnight"), QStringLiteral("Midnight Pro"), 84, QColor("#1e293b"), QColor("#090d16"), 135.0, 14, 48, 0.62, true, true},
    };
}

QImage applyPreset(const QImage& source, const AestheticPreset& preset)
{
    if (source.isNull()) {
        return source;
    }
    if (preset.id == QStringLiteral("none") || (preset.padding <= 0 && preset.cornerRadius <= 0 && !preset.windowChrome)) {
        return source;
    }

    const int chromeHeight = preset.windowChrome ? 32 : 0;
    const int pad = std::max(preset.padding, preset.shadowBlur / 2 + 12);
    const int cardW = source.width();
    const int cardH = source.height() + chromeHeight;
    const int outW = cardW + 2 * pad;
    const int outH = cardH + 2 * pad;

    QImage canvas(outW, outH, QImage::Format_ARGB32);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Fundo em gradiente linear
    const double rad = preset.gradientAngle * 3.14159265358979323846 / 180.0;
    const double halfSpan = (outW * std::abs(std::cos(rad)) + outH * std::abs(std::sin(rad))) / 2.0;
    const QPointF center(outW / 2.0, outH / 2.0);
    const QPointF start = center - QPointF(std::cos(rad) * halfSpan, std::sin(rad) * halfSpan);
    const QPointF end = center + QPointF(std::cos(rad) * halfSpan, std::sin(rad) * halfSpan);
    QLinearGradient gradient(start, end);
    gradient.setColorAt(0.0, preset.backgroundTop);
    gradient.setColorAt(1.0, preset.backgroundBottom);
    painter.fillRect(QRect(0, 0, outW, outH), gradient);

    // Sombra suave: várias camadas arredondadas translúcidas dilatadas (rápido e determinístico)
    if (preset.shadowBlur > 0 && preset.shadowOpacity > 0.0) {
        const int layers = 16;
        for (int i = layers; i >= 1; --i) {
            const double t = static_cast<double>(i) / layers;
            const int spread = qRound(t * preset.shadowBlur * 0.6);
            const int alpha = qRound(255.0 * preset.shadowOpacity * 0.09 * (1.0 - t * 0.4));
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(8, 12, 24, std::min(alpha, 80)));
            painter.drawRoundedRect(QRect(pad - spread, pad - spread + qRound(10 * (1.0 - t * 0.5)),
                                          cardW + 2 * spread, cardH + 2 * spread),
                                    preset.cornerRadius + spread, preset.cornerRadius + spread);
        }
    }

    // Desenha barra de janela opcional (3 botões estilo macOS)
    if (preset.windowChrome) {
        QPainterPath topPath;
        topPath.addRoundedRect(QRectF(pad, pad, cardW, chromeHeight + preset.cornerRadius), preset.cornerRadius, preset.cornerRadius);
        // Canto inferior da barra reto
        topPath.addRect(QRectF(pad, pad + chromeHeight, cardW, preset.cornerRadius));
        painter.fillPath(topPath, QColor(30, 34, 44, 245));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#ef4444"));
        painter.drawEllipse(QPointF(pad + 20, pad + chromeHeight / 2.0), 5.5, 5.5);
        painter.setBrush(QColor("#f59e0b"));
        painter.drawEllipse(QPointF(pad + 38, pad + chromeHeight / 2.0), 5.5, 5.5);
        painter.setBrush(QColor("#22c55e"));
        painter.drawEllipse(QPointF(pad + 56, pad + chromeHeight / 2.0), 5.5, 5.5);
    }

    // Imagem da captura com cantos arredondados
    QPainterPath clip;
    clip.addRoundedRect(QRectF(pad, pad + chromeHeight, cardW, source.height()), preset.cornerRadius, preset.cornerRadius);
    painter.save();
    painter.setClipPath(clip);
    painter.drawImage(QPoint(pad, pad + chromeHeight), source);
    painter.restore();

    if (preset.windowBorder) {
        QPainterPath border;
        border.addRoundedRect(QRectF(pad, pad, cardW, cardH), preset.cornerRadius, preset.cornerRadius);
        painter.setPen(QPen(QColor(255, 255, 255, 55), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(border);
    }

    painter.end();
    return canvas;
}

QString userPresetsFilePath(const QString& configurationDirectory)
{
    return QDir(configurationDirectory).filePath(QStringLiteral("aesthetic-presets.json"));
}

bool saveUserPresets(const QVector<AestheticPreset>& presets, const QString& configurationDirectory, QString* errorMessage)
{
    QDir().mkpath(configurationDirectory);
    QJsonArray array;
    for (const AestheticPreset& preset : presets) {
        array.append(preset.toJson());
    }
    QSaveFile file(userPresetsFilePath(configurationDirectory));
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    file.write(QJsonDocument(array).toJson());
    return file.commit();
}

QVector<AestheticPreset> loadUserPresets(const QString& configurationDirectory)
{
    QVector<AestheticPreset> result;
    QFile file(userPresetsFilePath(configurationDirectory));
    if (!file.open(QIODevice::ReadOnly)) {
        return result;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isArray()) {
        return result;
    }
    for (const QJsonValue& value : doc.array()) {
        const AestheticPreset preset = AestheticPreset::fromJson(value.toObject());
        if (!preset.id.isEmpty()) {
            result.append(preset);
        }
    }
    return result;
}

bool removeUserPreset(const QString& presetId, const QString& configurationDirectory, QString* errorMessage)
{
    QVector<AestheticPreset> presets = loadUserPresets(configurationDirectory);
    for (int i = 0; i < presets.size(); ++i) {
        if (presets.at(i).id == presetId) {
            presets.removeAt(i);
            return saveUserPresets(presets, configurationDirectory, errorMessage);
        }
    }
    if (errorMessage != nullptr) {
        *errorMessage = QStringLiteral("Preset not found: %1").arg(presetId);
    }
    return false;
}

} // namespace AestheticRenderer
