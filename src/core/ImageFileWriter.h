#pragma once

#include "core/ApplicationSettings.h"

#include <QImage>
#include <QString>

namespace ImageFileWriter {

bool saveImage(const QImage& image, const QString& requestedPath,
               const ApplicationSettings& settings,
               QString* savedPath = nullptr, QString* errorMessage = nullptr);

} // namespace ImageFileWriter
