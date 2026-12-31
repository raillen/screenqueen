#pragma once

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QString>
#include <QVector>

// Ajustes de correção de cor aplicados sobre a imagem base (antes das anotações ou exportados juntos).
struct ColorAdjustment {
    double exposure = 0.0;     // -1.0 .. +1.0 (escuro .. claro)
    double contrast = 0.0;     // -1.0 .. +1.0
    double saturation = 0.0;   // -1.0 (P&B) .. +1.0
    double sharpness = 0.0;    // 0.0 .. 1.0 (máscara de nitidez)
    int temperature = 0;       // -100 (frio/azul) .. +100 (quente/âmbar)

    bool isIdentity() const;
    QJsonObject toJson() const;
    static ColorAdjustment fromJson(const QJsonObject& object);
};

QImage applyColorAdjustment(const QImage& source, const ColorAdjustment& adjustment);

// Preset estético pronto para compartilhar (estilo CleanShot X / Shots.so).
struct AestheticPreset {
    QString id;
    QString name;
    int padding = 64;             // espaço externo ao redor da captura (px)
    QColor backgroundTop { QStringLiteral("#1e293b") };
    QColor backgroundBottom { QStringLiteral("#0f172a") };
    double gradientAngle = 45.0;  // graus
    int cornerRadius = 12;        // arredondamento da captura
    int shadowBlur = 36;          // desfoque da sombra suave
    double shadowOpacity = 0.45;  // 0.0 .. 1.0
    bool windowChrome = false;    // desenha barra de título com os 3 botões
    bool windowBorder = true;     // borda sutil clara ao redor da captura

    QJsonObject toJson() const;
    static AestheticPreset fromJson(const QJsonObject& object);
};

namespace AestheticRenderer {

QVector<AestheticPreset> builtInPresets();
QImage applyPreset(const QImage& source, const AestheticPreset& preset);

// Persistência dos presets personalizados do usuário em JSON dentro do diretório de configurações.
QString userPresetsFilePath(const QString& configurationDirectory);
bool saveUserPresets(const QVector<AestheticPreset>& presets, const QString& configurationDirectory, QString* errorMessage = nullptr);
QVector<AestheticPreset> loadUserPresets(const QString& configurationDirectory);
bool removeUserPreset(const QString& presetId, const QString& configurationDirectory, QString* errorMessage = nullptr);

} // namespace AestheticRenderer
