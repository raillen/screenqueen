#include "core/I18n.h"

#include <QFile>
#include <QVector>

namespace {

QHash<QString, QHash<QString, QString>> s_catalogs;
QString s_currentLanguage = QStringLiteral("pt_BR");
bool s_initialized = false;

QString unescapeDoubleQuoted(const QString& raw)
{
    QString result;
    result.reserve(raw.size());
    for (int index = 0; index < raw.size(); ++index) {
        const QChar ch = raw.at(index);
        if (ch != QLatin1Char('\\') || index + 1 >= raw.size()) {
            result.append(ch);
            continue;
        }
        const QChar next = raw.at(++index);
        switch (next.toLatin1()) {
        case 'n': result.append(QLatin1Char('\n')); break;
        case 't': result.append(QLatin1Char('\t')); break;
        case 'r': result.append(QLatin1Char('\r')); break;
        case '"': result.append(QLatin1Char('"')); break;
        case '\\': result.append(QLatin1Char('\\')); break;
        default: result.append(next); break;
        }
    }
    return result;
}

int stripInlineComment(const QString& value)
{
    bool inDouble = false;
    bool inSingle = false;
    for (int index = 0; index < value.size(); ++index) {
        const QChar ch = value.at(index);
        if (ch == QLatin1Char('"') && !inSingle && (index == 0 || value.at(index - 1) != QLatin1Char('\\'))) {
            inDouble = !inDouble;
        } else if (ch == QLatin1Char('\'') && !inDouble) {
            inSingle = !inSingle;
        } else if (ch == QLatin1Char('#') && !inDouble && !inSingle
                   && (index == 0 || value.at(index - 1) == QLatin1Char(' '))) {
            return index;
        }
    }
    return value.size();
}

bool findKeyValueColon(const QString& content, int* outColon)
{
    bool inDouble = false;
    bool inSingle = false;
    for (int index = 0; index < content.size(); ++index) {
        const QChar ch = content.at(index);
        if (ch == QLatin1Char('"') && !inSingle && (index == 0 || content.at(index - 1) != QLatin1Char('\\'))) {
            inDouble = !inDouble;
        } else if (ch == QLatin1Char('\'') && !inDouble) {
            if (inSingle && index + 1 < content.size() && content.at(index + 1) == QLatin1Char('\'')) {
                ++index; // skip escaped '' inside single quotes
            } else {
                inSingle = !inSingle;
            }
        } else if (ch == QLatin1Char(':') && !inDouble && !inSingle
                   && (index + 1 == content.size() || content.at(index + 1).isSpace())) {
            *outColon = index;
            return true;
        }
    }
    return false;
}

void loadBundledCatalogsIfNeeded()
{
    if (s_initialized) {
        return;
    }
    const struct {
        const char* code;
        const char* resourcePath;
    } bundled[] = {
        {"pt_BR", ":/i18n/pt_BR.yaml"},
        {"en_US", ":/i18n/en_US.yaml"},
    };
    for (const auto& entry : bundled) {
        QFile file(QString::fromLatin1(entry.resourcePath));
        if (file.open(QIODevice::ReadOnly)) {
            const QHash<QString, QString> parsed = I18n::parseYamlDictionary(QString::fromUtf8(file.readAll()));
            if (!parsed.isEmpty()) {
                s_catalogs.insert(QString::fromLatin1(entry.code), parsed);
            }
        }
    }
    s_initialized = true;
}

} // namespace

QHash<QString, QString> I18n::parseYamlDictionary(const QString& yamlText, QString* errorMessage)
{
    QHash<QString, QString> result;
    struct Level {
        int indent = -1;
        QString prefix;
    };
    QVector<Level> stack;
    stack.append({-1, QString()});

    const QStringList lines = yamlText.split(QLatin1Char('\n'));
    for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        QString line = lines.at(lineIndex);
        if (!line.isEmpty() && line.back() == QLatin1Char('\r')) {
            line.chop(1);
        }
        const QString trimmedLine = line.trimmed();
        if (trimmedLine.isEmpty() || trimmedLine.startsWith(QLatin1Char('#'))
            || trimmedLine == QStringLiteral("---") || trimmedLine == QStringLiteral("...")) {
            continue;
        }

        int indent = 0;
        while (indent < line.size() && line.at(indent) == QLatin1Char(' ')) {
            ++indent;
        }
        if (indent < line.size() && line.at(indent) == QLatin1Char('\t')) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Tab indentation in YAML on line %1").arg(lineIndex + 1);
            }
            return {};
        }

        const QString content = line.mid(indent);
        int colonIndex = -1;
        if (!findKeyValueColon(content, &colonIndex)) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Line missing valid colon (%1): %2").arg(lineIndex + 1).arg(content);
            }
            return {};
        }

        QString key = content.left(colonIndex).trimmed();
        if (key.size() >= 2 && key.startsWith(QLatin1Char('"')) && key.endsWith(QLatin1Char('"'))) {
            key = unescapeDoubleQuoted(key.mid(1, key.size() - 2));
        } else if (key.size() >= 2 && key.startsWith(QLatin1Char('\'')) && key.endsWith(QLatin1Char('\''))) {
            key = key.mid(1, key.size() - 2);
            key.replace(QStringLiteral("''"), QStringLiteral("'"));
        }
        if (key.isEmpty()) {
            continue;
        }

        while (stack.size() > 1 && indent <= stack.last().indent) {
            stack.removeLast();
        }
        const QString parentPrefix = stack.last().prefix;
        const QString fullKey = parentPrefix.isEmpty() ? key : parentPrefix + QLatin1Char('.') + key;

        QString rawValue = content.mid(colonIndex + 1).trimmed();
        if (rawValue.isEmpty() || rawValue.startsWith(QLatin1Char('#'))) {
            stack.append({indent, fullKey});
            continue;
        }

        QString value;
        if (rawValue.startsWith(QLatin1Char('"'))) {
            int endQuote = -1;
            for (int index = 1; index < rawValue.size(); ++index) {
                if (rawValue.at(index) == QLatin1Char('"') && rawValue.at(index - 1) != QLatin1Char('\\')) {
                    endQuote = index;
                    break;
                }
            }
            if (endQuote < 0) {
                if (errorMessage != nullptr) {
                    *errorMessage = QStringLiteral("Unclosed double quote on line %1").arg(lineIndex + 1);
                }
                return {};
            }
            value = unescapeDoubleQuoted(rawValue.mid(1, endQuote - 1));
        } else if (rawValue.startsWith(QLatin1Char('\''))) {
            int endQuote = -1;
            for (int index = 1; index < rawValue.size(); ++index) {
                if (rawValue.at(index) == QLatin1Char('\'')) {
                    if (index + 1 < rawValue.size() && rawValue.at(index + 1) == QLatin1Char('\'')) {
                        ++index; // escaped ''
                    } else {
                        endQuote = index;
                        break;
                    }
                }
            }
            if (endQuote < 0) {
                if (errorMessage != nullptr) {
                    *errorMessage = QStringLiteral("Unclosed single quote on line %1").arg(lineIndex + 1);
                }
                return {};
            }
            value = rawValue.mid(1, endQuote - 1);
            value.replace(QStringLiteral("''"), QStringLiteral("'"));
        } else {
            const int commentIndex = stripInlineComment(rawValue);
            value = rawValue.left(commentIndex).trimmed();
            if (value == QStringLiteral("null") || value == QStringLiteral("~")) {
                value.clear();
            }
        }
        result.insert(fullKey, value);
    }
    return result;
}

void I18n::initialize(const QString& languageCode)
{
    loadBundledCatalogsIfNeeded();
    setLanguage(languageCode);
}

bool I18n::setLanguage(const QString& languageCode)
{
    loadBundledCatalogsIfNeeded();
    const QString clean = languageCode.trimmed();
    if (s_catalogs.contains(clean)) {
        s_currentLanguage = clean;
        return true;
    }
    return false;
}

QString I18n::currentLanguage()
{
    return s_currentLanguage;
}

QStringList I18n::availableLanguages()
{
    loadBundledCatalogsIfNeeded();
    QStringList languages = s_catalogs.keys();
    languages.sort();
    return languages;
}

QString I18n::text(const char* key)
{
    return text(QString::fromLatin1(key));
}

QString I18n::text(const QString& key)
{
    loadBundledCatalogsIfNeeded();
    const auto langIt = s_catalogs.constFind(s_currentLanguage);
    if (langIt != s_catalogs.cend() && langIt->contains(key)) {
        return langIt->value(key);
    }
    const auto fallbackIt = s_catalogs.constFind(QStringLiteral("pt_BR"));
    if (fallbackIt != s_catalogs.cend() && fallbackIt->contains(key)) {
        return fallbackIt->value(key);
    }
    return key;
}
