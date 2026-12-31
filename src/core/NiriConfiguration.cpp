#include "core/NiriConfiguration.h"
#include "core/I18n.h"

#include "core/FileNaming.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {

struct SectionBounds {
    int openingBrace = -1;
    int closingBrace = -1;
};

std::optional<SectionBounds> findSectionBounds(const QString& text, const QString& sectionName)
{
    const QRegularExpression expression(
        QStringLiteral("(?m)^[ \\t]*%1[ \\t]*\\{").arg(QRegularExpression::escape(sectionName)));
    QRegularExpressionMatch match = expression.match(text);
    while (match.hasMatch()) {
        const int opening = match.capturedEnd() - 1;
        bool inString = false;
        bool escaped = false;
        bool lineComment = false;
        int depth = 1;
        for (int index = opening + 1; index < text.size(); ++index) {
            const QChar character = text.at(index);
            if (lineComment) {
                if (character == QLatin1Char('\n')) {
                    lineComment = false;
                }
                continue;
            }
            if (inString) {
                if (escaped) {
                    escaped = false;
                } else if (character == QLatin1Char('\\')) {
                    escaped = true;
                } else if (character == QLatin1Char('"')) {
                    inString = false;
                }
                continue;
            }
            if (character == QLatin1Char('"')) {
                inString = true;
                continue;
            }
            if (character == QLatin1Char('/') && index + 1 < text.size() && text.at(index + 1) == QLatin1Char('/')) {
                lineComment = true;
                ++index;
                continue;
            }
            if (character == QLatin1Char('{')) {
                ++depth;
            } else if (character == QLatin1Char('}')) {
                --depth;
                if (depth == 0) {
                    return SectionBounds {opening, index};
                }
            }
        }
        match = expression.match(text, match.capturedEnd());
    }
    return std::nullopt;
}

QString indentBlock(const QString& block, const QString& indentation)
{
    const QStringList lines = block.split(QLatin1Char('\n'));
    QStringList indented;
    indented.reserve(lines.size());
    for (const QString& line : lines) {
        if (line.isEmpty()) {
            indented.append(line);
        } else {
            indented.append(indentation + line);
        }
    }
    return indented.join(QLatin1Char('\n'));
}

bool insertBlockInsideBinds(QString& configText, const QString& block, QString* errorMessage)
{
    const std::optional<SectionBounds> binds = findSectionBounds(configText, QStringLiteral("binds"));
    if (!binds.has_value()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.bindsSectionMissing");
        }
        return false;
    }

    QString indentedBlock = indentBlock(block, QStringLiteral("    "));
    if (!indentedBlock.endsWith(QLatin1Char('\n'))) {
        indentedBlock += QLatin1Char('\n');
    }

    const int closingLineStart = configText.lastIndexOf(QLatin1Char('\n'), binds->closingBrace - 1) + 1;
    const QString closingLine = configText.mid(closingLineStart, binds->closingBrace - closingLineStart);
    if (closingLine.trimmed().isEmpty()) {
        configText.insert(closingLineStart, indentedBlock);
    } else {
        QString insertion = indentedBlock;
        if (binds->closingBrace > 0 && configText.at(binds->closingBrace - 1) != QLatin1Char('\n')) {
            insertion.prepend(QLatin1Char('\n'));
        }
        configText.insert(binds->closingBrace, insertion);
    }
    return true;
}

} // namespace

QStringList ShortcutBindings::all() const
{
    return freeze.isEmpty() ? QStringList{region, window, monitor, full, open}
                            : QStringList{region, window, monitor, full, open, freeze};
}

QString NiriConfiguration::markerStart()
{
    return QStringLiteral("// >>> screenqueen shortcuts >>>");
}

QString NiriConfiguration::markerEnd()
{
    return QStringLiteral("// <<< screenqueen shortcuts <<<");
}

QString NiriConfiguration::systemMarkerStart()
{
    return QStringLiteral("// >>> screenqueen system default >>>");
}

QString NiriConfiguration::systemMarkerEnd()
{
    return QStringLiteral("// <<< screenqueen system default <<<");
}

QString NiriConfiguration::disabledScreenshotPrefix()
{
    return QStringLiteral("// screenqueen-default-off: ");
}

QString NiriConfiguration::configFilePath()
{
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    }
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.config");
    }
    return QDir::cleanPath(base) + QStringLiteral("/niri/config.kdl");
}

ScreenshotPathSetting NiriConfiguration::parseScreenshotPathFromText(const QString& configText)
{
    ScreenshotPathSetting setting;
    const QStringList lines = configText.split(QLatin1Char('\n'));
    const QRegularExpression expression(QStringLiteral("^\\s*screenshot-path\\s+(.+)$"));

    for (const QString& rawLine : lines) {
        QString line = rawLine;
        const int commentIndex = line.indexOf(QStringLiteral("//"));
        if (commentIndex >= 0) {
            line = line.left(commentIndex);
        }
        const QRegularExpressionMatch match = expression.match(line);
        if (!match.hasMatch()) {
            continue;
        }

        setting.found = true;
        QString value = match.captured(1).trimmed();
        if (value == QStringLiteral("null")) {
            setting.enabled = false;
            setting.path.clear();
            return setting;
        }

        if (value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')) && value.size() >= 2) {
            value = value.mid(1, value.size() - 2);
            value.replace(QStringLiteral("\\\""), QStringLiteral("\""));
            value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
            setting.enabled = true;
            setting.path = FileNaming::expandUserPath(value);
            return setting;
        }

        return setting;
    }

    return setting;
}

ScreenshotPathSetting NiriConfiguration::readScreenshotPathSetting()
{
    QFile file(configFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        return ScreenshotPathSetting {};
    }
    return parseScreenshotPathFromText(QString::fromUtf8(file.readAll()));
}

bool NiriConfiguration::validateShortcut(const QString& shortcut)
{
    const QString trimmed = shortcut.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    static const QRegularExpression allowed(QStringLiteral("^[A-Za-z0-9_+]+$"));
    if (!allowed.match(trimmed).hasMatch()) {
        return false;
    }
    const QStringList parts = trimmed.split(QLatin1Char('+'));
    for (const QString& part : parts) {
        if (part.isEmpty()) {
            return false;
        }
    }
    return true;
}

QStringList NiriConfiguration::validateShortcutBindings(const ShortcutBindings& bindings)
{
    QStringList errors;
    const QStringList values = bindings.all();
    const QStringList names = {
        I18n::text("capture.region"),
        I18n::text("capture.window"),
        I18n::text("capture.monitor"),
        I18n::text("capture.allScreens"),
        I18n::text("settings.openAppAction"),
        I18n::text("capture.freezeMode"),
    };
    if (bindings.freeze.trimmed().isEmpty() && names.size() > values.size()) {
        // names has extra item; guard size below uses values.size()
    }

    for (int index = 0; index < values.size(); ++index) {
        const QString value = values.at(index).trimmed();
        if (value.isEmpty()) {
            continue;
        }
        if (!validateShortcut(value)) {
            errors.append(I18n::text("msg.shortcutInvalidFormat").arg(names.at(index), value));
        }
    }

    for (int first = 0; first < values.size(); ++first) {
        if (values.at(first).trimmed().isEmpty()) {
            continue;
        }
        for (int second = first + 1; second < values.size(); ++second) {
            if (values.at(first).compare(values.at(second), Qt::CaseInsensitive) == 0) {
                errors.append(I18n::text("msg.shortcutDuplicate").arg(values.at(first)));
            }
        }
    }

    return errors;
}

QStringList NiriConfiguration::findBindConflicts(const QString& configText, const ShortcutBindings& bindings)
{
    QStringList conflicts;
    QString text = configText;
    QString ignoredError;
    removeShortcutBlock(text, &ignoredError);

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        QString line = rawLine;
        const int commentIndex = line.indexOf(QStringLiteral("//"));
        if (commentIndex >= 0) {
            line = line.left(commentIndex);
        }
        const int braceIndex = line.indexOf(QLatin1Char('{'));
        if (braceIndex < 0) {
            continue;
        }
        const QString bindPart = line.left(braceIndex);
        for (const QString& shortcut : bindings.all()) {
            const QString value = shortcut.trimmed();
            if (value.isEmpty()) {
                continue;
            }
            static const QString boundaryStart = QStringLiteral("(^|[\\s,])");
            static const QString boundaryEnd = QStringLiteral("([\\s,]|$)");
            const QRegularExpression expression(
                boundaryStart + QRegularExpression::escape(value) + boundaryEnd,
                QRegularExpression::CaseInsensitiveOption);
            if (expression.match(bindPart).hasMatch()) {
                conflicts.append(value);
            }
        }
    }

    conflicts.removeDuplicates();
    return conflicts;
}

QString NiriConfiguration::quoteKdlString(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    escaped.replace(QStringLiteral("\n"), QStringLiteral("\\n"));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString NiriConfiguration::buildShortcutBlock(const ShortcutBindings& bindings, const QString& executablePath)
{
    const QString quotedExecutable = quoteKdlString(executablePath);
    QString block;
    block += markerStart() + QLatin1Char('\n');
    block += QStringLiteral("// Gerado pelo ScreenQueen. Este bloco pode ser removido pela interface do app.\n");

    const struct Entry {
        QString shortcut;
        QStringList arguments;
        QString description;
    } entries[] = {
        {bindings.region, {QStringLiteral("capture"), QStringLiteral("--mode"), QStringLiteral("region")},
         I18n::text("capture.region")},
        {bindings.window, {QStringLiteral("capture"), QStringLiteral("--mode"), QStringLiteral("window")},
         I18n::text("capture.window")},
        {bindings.monitor, {QStringLiteral("capture"), QStringLiteral("--mode"), QStringLiteral("monitor")},
         I18n::text("capture.monitor")},
        {bindings.full, {QStringLiteral("capture"), QStringLiteral("--mode"), QStringLiteral("full")},
         I18n::text("capture.allScreens")},
        {bindings.open, {QStringLiteral("window")}, I18n::text("settings.openAppAction")},
        {bindings.freeze, {QStringLiteral("capture"), QStringLiteral("--mode"), QStringLiteral("freeze")}, I18n::text("capture.freezeMode")},
    };

    for (const Entry& entry : entries) {
        const QString shortcut = entry.shortcut.trimmed();
        if (shortcut.isEmpty()) {
            continue;
        }
        QStringList arguments;
        for (const QString& argument : entry.arguments) {
            arguments.append(quoteKdlString(argument));
        }
        block += QStringLiteral("%1 repeat=false { spawn %2 %3; } // %4\n")
                     .arg(shortcut, quotedExecutable, arguments.join(QLatin1Char(' ')), entry.description);
    }

    block += markerEnd() + QLatin1Char('\n');
    return block;
}

QString NiriConfiguration::buildSystemDefaultBlock(const QString& executablePath)
{
    const QString quotedExecutable = quoteKdlString(executablePath);
    QString block;
    block += systemMarkerStart() + QLatin1Char('\n');
    block += QStringLiteral("// Generated by ScreenQueen. Print/Ctrl+Print/Alt+Print now use ScreenQueen.\n");
    block += QStringLiteral("Print repeat=false { spawn %1 \"capture\" \"--mode\" \"region\"; } // Capturar região\n")
                 .arg(quotedExecutable);
    block += QStringLiteral("Ctrl+Print repeat=false { spawn %1 \"capture\" \"--mode\" \"screen\"; } // Capturar tela focada\n")
                 .arg(quotedExecutable);
    block += QStringLiteral("Alt+Print repeat=false { spawn %1 \"capture\" \"--mode\" \"window\"; } // Capturar janela\n")
                 .arg(quotedExecutable);
    block += systemMarkerEnd() + QLatin1Char('\n');
    return block;
}

bool NiriConfiguration::applyShortcutBlock(QString& configText, const QString& block, QString* errorMessage)
{
    const bool hadStart = configText.contains(markerStart());
    const bool hadEnd = configText.contains(markerEnd());
    if (hadStart != hadEnd) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.shortcutBlockIncomplete");
        }
        return false;
    }

    QString updated = configText;
    if (hadStart) {
        QString error;
        if (!removeShortcutBlock(updated, &error)) {
            if (errorMessage != nullptr) {
                *errorMessage = error;
            }
            return false;
        }
    }

    if (!insertBlockInsideBinds(updated, block, errorMessage)) {
        return false;
    }
    configText = updated;
    return true;
}

bool NiriConfiguration::removeShortcutBlock(QString& configText, QString* errorMessage)
{
    const int start = configText.indexOf(markerStart());
    const int end = configText.indexOf(markerEnd());
    if (start < 0 && end < 0) {
        return true;
    }
    if (start < 0 || end < 0 || end < start) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.shortcutMarkersInconsistent");
        }
        return false;
    }

    const int endOffset = end + markerEnd().size();
    int removalStart = start;
    int removalEnd = endOffset;
    while (removalEnd < configText.size() && configText.at(removalEnd) == QLatin1Char('\n')) {
        ++removalEnd;
    }
    while (removalStart > 0 && configText.at(removalStart - 1) == QLatin1Char('\n')) {
        --removalStart;
    }
    configText.remove(removalStart, removalEnd - removalStart);
    return true;
}

bool NiriConfiguration::hasShortcutBlock(const QString& configText)
{
    return configText.contains(markerStart()) && configText.contains(markerEnd());
}

bool NiriConfiguration::hasSystemDefaultBlock(const QString& configText)
{
    return configText.contains(systemMarkerStart()) && configText.contains(systemMarkerEnd());
}

bool NiriConfiguration::isShortcutBlockInsideBinds(const QString& configText)
{
    if (!hasShortcutBlock(configText)) {
        return false;
    }
    const std::optional<SectionBounds> binds = findSectionBounds(configText, QStringLiteral("binds"));
    if (!binds.has_value()) {
        return false;
    }
    const int start = configText.indexOf(markerStart());
    const int end = configText.indexOf(markerEnd());
    return start > binds->openingBrace && end < binds->closingBrace;
}

bool NiriConfiguration::commentNiriScreenshotBinds(QString& configText, QStringList* conflicts, QString* errorMessage)
{
    static const QRegularExpression keyExpression(
        QStringLiteral("^\\s*(Print|Ctrl\\+Print|Alt\\+Print)(?=\\s|\\{|,)\\s*"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression screenshotAction(
        QStringLiteral("\\b(?:screenshot-screen|screenshot-window|screenshot)\\s*;"),
        QRegularExpression::CaseInsensitiveOption);

    const QString prefix = disabledScreenshotPrefix();
    const QStringList lines = configText.split(QLatin1Char('\n'));
    QVector<QString> updatedLines;
    updatedLines.reserve(lines.size());
    bool insideSystemBlock = false;

    for (const QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed == systemMarkerStart()) {
            insideSystemBlock = true;
            updatedLines.append(line);
            continue;
        }
        if (trimmed == systemMarkerEnd()) {
            insideSystemBlock = false;
            updatedLines.append(line);
            continue;
        }
        if (insideSystemBlock) {
            updatedLines.append(line);
            continue;
        }
        if (trimmed.startsWith(QStringLiteral("//")) || trimmed.isEmpty()) {
            updatedLines.append(line);
            continue;
        }

        const QRegularExpressionMatch keyMatch = keyExpression.match(line);
        if (!keyMatch.hasMatch()) {
            updatedLines.append(line);
            continue;
        }

        if (!line.contains(QLatin1Char('{')) || !line.contains(QLatin1Char('}'))) {
            if (errorMessage != nullptr) {
                *errorMessage = I18n::text("msg.bindMultipleLines")
                                    .arg(keyMatch.captured(1));
            }
            return false;
        }

        const int braceStart = line.indexOf(QLatin1Char('{'));
        const int braceEnd = line.indexOf(QLatin1Char('}'), braceStart);
        const QString actionText = line.mid(braceStart + 1, braceEnd - braceStart - 1);
        if (!screenshotAction.match(actionText).hasMatch()) {
            if (conflicts != nullptr) {
                conflicts->append(keyMatch.captured(1));
            }
            updatedLines.append(line);
            continue;
        }

        const int firstNonSpace = line.indexOf(QRegularExpression(QStringLiteral("\\S")));
        if (firstNonSpace < 0) {
            updatedLines.append(line);
            continue;
        }
        updatedLines.append(line.left(firstNonSpace) + prefix + line.mid(firstNonSpace));
    }

    configText = updatedLines.join(QLatin1Char('\n'));
    return true;
}

bool NiriConfiguration::restoreNiriScreenshotBinds(QString& configText, bool* changed)
{
    const QString prefix = disabledScreenshotPrefix();
    const QStringList lines = configText.split(QLatin1Char('\n'));
    QVector<QString> updatedLines;
    updatedLines.reserve(lines.size());
    bool anyChanged = false;

    for (const QString& line : lines) {
        const int prefixIndex = line.indexOf(prefix);
        if (prefixIndex >= 0) {
            updatedLines.append(line.left(prefixIndex) + line.mid(prefixIndex + prefix.size()));
            anyChanged = true;
        } else {
            updatedLines.append(line);
        }
    }

    configText = updatedLines.join(QLatin1Char('\n'));
    if (changed != nullptr) {
        *changed = anyChanged;
    }
    return true;
}

bool NiriConfiguration::applySystemDefaultBlock(QString& configText, const QString& block, QString* errorMessage)
{
    const bool hadStart = configText.contains(systemMarkerStart());
    const bool hadEnd = configText.contains(systemMarkerEnd());
    if (hadStart != hadEnd) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.systemBlockIncomplete");
        }
        return false;
    }

    QString updated = configText;
    if (hadStart) {
        QString error;
        if (!removeSystemDefaultBlock(updated, &error)) {
            if (errorMessage != nullptr) {
                *errorMessage = error;
            }
            return false;
        }
    }

    if (!insertBlockInsideBinds(updated, block, errorMessage)) {
        return false;
    }
    configText = updated;
    return true;
}

bool NiriConfiguration::removeSystemDefaultBlock(QString& configText, QString* errorMessage)
{
    const int start = configText.indexOf(systemMarkerStart());
    const int end = configText.indexOf(systemMarkerEnd());
    if (start < 0 && end < 0) {
        return true;
    }
    if (start < 0 || end < 0 || end < start) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.systemMarkersInconsistent");
        }
        return false;
    }

    int removalStart = start;
    int removalEnd = end + systemMarkerEnd().size();
    while (removalEnd < configText.size() && configText.at(removalEnd) == QLatin1Char('\n')) {
        ++removalEnd;
    }
    while (removalStart > 0 && configText.at(removalStart - 1) == QLatin1Char('\n')) {
        --removalStart;
    }
    configText.remove(removalStart, removalEnd - removalStart);
    return true;
}
