#pragma once

#include <QString>

class QWidget;

namespace SaveFileDialog {

QString chooseSaveImagePath(QWidget* parent, const QString& defaultPath, const QString& preferredFormat);

} // namespace SaveFileDialog
