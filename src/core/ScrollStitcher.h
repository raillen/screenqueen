#pragma once

#include <QImage>
#include <QString>
#include <QVector>

namespace ScrollStitcher {

struct StitchMatch {
    int overlapPixels = 0;   // quanto do topo do novo quadro repete o fim do acumulado
    double score = 0.0;      // 0 = idêntico; maior = menos parecido
    bool reachedBottom = false; // true quando o quadro novo é praticamente igual ao anterior (fim do scroll)
};

// Calcula a maior faixa de sobreposição entre a base da imagem `accumulated` e o topo de `nextFrame`.
// `searchBand` limita a altura máxima de sobreposição procurada (padrão: 60% da altura do frame).
StitchMatch matchOverlap(const QImage& accumulated, const QImage& nextFrame, int minOverlap = 16, int searchBand = 0);

// Costura verticalmente removendo cortes repetidos. Retorna false se larguras não forem compatíveis.
bool appendStitched(const QImage& nextFrame, QImage* accumulated, QString* errorMessage = nullptr);

} // namespace ScrollStitcher
