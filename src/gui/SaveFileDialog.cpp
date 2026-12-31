#include "gui/SaveFileDialog.h"
#include "core/I18n.h"

#include "core/FileNaming.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QStringList>

namespace SaveFileDialog {

QString chooseSaveImagePath(QWidget* parent, const QString& defaultPath, const QString& preferredFormat)
{
    const QString preferredFilter = FileNaming::fileDialogFilterForFormat(preferredFormat);
    QStringList filters = {preferredFilter};
    for (const QString& format : {QStringLiteral("png"), QStringLiteral("jpeg"), QStringLiteral("webp")}) {
        const QString filter = FileNaming::fileDialogFilterForFormat(format);
        if (!filters.contains(filter)) {
            filters.append(filter);
        }
    }

    QString selectedFilter = preferredFilter;
    const QString path = QFileDialog::getSaveFileName(parent, I18n::text("common.saveAs"), defaultPath,
                                                      filters.join(QStringLiteral(";;")),
                                                      &selectedFilter);
    if (path.isEmpty()) {
        return QString();
    }

    QString formatFromPath = FileNaming::imageFormatFromExtension(QFileInfo(path).suffix());
    if (formatFromPath.isEmpty()) {
        if (selectedFilter.contains(QStringLiteral("JPEG"))) {
            formatFromPath = QStringLiteral("jpeg");
        } else if (selectedFilter.contains(QStringLiteral("WebP"))) {
            formatFromPath = QStringLiteral("webp");
        } else {
            formatFromPath = QStringLiteral("png");
        }
    }
    return FileNaming::ensureFileExtension(path, formatFromPath);
}

} // namespace SaveFileDialog
