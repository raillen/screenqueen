#include "core/ImageFileWriter.h"

#include "core/FileNaming.h"

#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QSaveFile>

#include <algorithm>

namespace ImageFileWriter {

bool saveImage(const QImage& image, const QString& requestedPath,
               const ApplicationSettings& settings,
               QString* savedPath, QString* errorMessage)
{
    if (image.isNull()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não há imagem para salvar.");
        }
        return false;
    }

    const QString trimmedPath = requestedPath.trimmed();
    if (trimmedPath.isEmpty() || trimmedPath.endsWith(QLatin1Char('/')) || QFileInfo(trimmedPath).isDir()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Informe um caminho de arquivo válido para salvar a imagem.");
        }
        return false;
    }

    QString fallbackFormat = settings.imageFormat.trimmed().toLower();
    if (fallbackFormat == QStringLiteral("jpg")) {
        fallbackFormat = QStringLiteral("jpeg");
    }
    if (fallbackFormat != QStringLiteral("png") && fallbackFormat != QStringLiteral("jpeg")
        && fallbackFormat != QStringLiteral("webp")) {
        fallbackFormat = QStringLiteral("png");
    }

    const QString path = FileNaming::ensureFileExtension(trimmedPath, fallbackFormat);
    const QFileInfo fileInfo(path);
    const QString explicitSuffix = fileInfo.suffix().trimmed();
    const QString format = FileNaming::imageFormatFromExtension(explicitSuffix);
    if (format.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Formato de imagem não suportado (.%1). Use PNG, JPEG ou WebP.")
                                .arg(explicitSuffix);
        }
        return false;
    }

    if (!QDir().mkpath(fileInfo.absolutePath())) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível criar a pasta %1.").arg(fileInfo.absolutePath());
        }
        return false;
    }

    QImage output = image;
    if (format == QStringLiteral("jpeg")) {
        QImage flattened(image.size(), QImage::Format_RGB32);
        flattened.fill(Qt::white);
        QPainter painter(&flattened);
        painter.drawImage(0, 0, image);
        painter.end();
        output = std::move(flattened);
    }

    const QString saveFormat = (format == QStringLiteral("jpeg")) ? QStringLiteral("JPEG") : format.toUpper();
    const int quality = (format == QStringLiteral("png")) ? -1 : std::clamp(settings.imageQuality, 1, 100);

    QSaveFile saveFile(path);
    if (!saveFile.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível abrir %1 para gravação: %2")
                                .arg(path, saveFile.errorString());
        }
        return false;
    }

    if (!output.save(&saveFile, saveFormat.toLatin1().constData(), quality)) {
        saveFile.cancelWriting();
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível codificar a imagem em %1.").arg(path);
        }
        return false;
    }

    if (!saveFile.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Não foi possível concluir a gravação em %1: %2")
                                .arg(path, saveFile.errorString());
        }
        return false;
    }

    if (savedPath != nullptr) {
        *savedPath = path;
    }
    return true;
}

} // namespace ImageFileWriter
