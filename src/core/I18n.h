#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

namespace I18n {

// Carrega os catálogos YAML embutidos (pt_BR e en_US) e aplica o idioma inicial.
void initialize(const QString& languageCode = QStringLiteral("pt_BR"));
bool setLanguage(const QString& languageCode);
QString currentLanguage();
QStringList availableLanguages();

// Tradução com fallback para pt_BR e, por último, para o próprio token.
QString text(const char* key);
QString text(const QString& key);

// Parser YAML restrito a mapeamentos aninhados com chaves escalares string (sem âncoras/tags).
QHash<QString, QString> parseYamlDictionary(const QString& yamlText, QString* errorMessage = nullptr);

} // namespace I18n
