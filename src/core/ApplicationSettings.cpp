#include "core/ApplicationSettings.h"
#include "core/I18n.h"

#include "core/FileNaming.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>
#include <QStandardPaths>

ApplicationSettings ApplicationSettings::createDefault()
{
    ApplicationSettings settings;
    settings.saveDirectory = FileNaming::defaultSaveDirectory();
    return settings;
}

QJsonObject ApplicationSettings::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("saveDirectory"), saveDirectory);
    object.insert(QStringLiteral("fileNamePattern"), fileNamePattern);
    object.insert(QStringLiteral("imageFormat"), imageFormat);
    object.insert(QStringLiteral("imageQuality"), imageQuality);
    object.insert(QStringLiteral("openEditorAfterCapture"), openEditorAfterCapture);
    object.insert(QStringLiteral("copyAfterCapture"), copyAfterCapture);
    object.insert(QStringLiteral("includeCursor"), includeCursor);
    object.insert(QStringLiteral("notificationsEnabled"), notificationsEnabled);
    object.insert(QStringLiteral("startAutomatically"), startAutomatically);
    object.insert(QStringLiteral("trayEnabled"), trayEnabled);
    object.insert(QStringLiteral("captureDelaySeconds"), captureDelaySeconds);
    object.insert(QStringLiteral("theme"), theme);
    object.insert(QStringLiteral("language"), language);
    object.insert(QStringLiteral("showSelectionDimensions"), showSelectionDimensions);
    object.insert(QStringLiteral("askWhereToSave"), askWhereToSave);
    object.insert(QStringLiteral("annotationColor"), annotationColor.name(QColor::HexArgb));
    object.insert(QStringLiteral("annotationWidth"), annotationWidth);
    object.insert(QStringLiteral("regionShortcut"), regionShortcut);
    object.insert(QStringLiteral("windowShortcut"), windowShortcut);
    object.insert(QStringLiteral("monitorShortcut"), monitorShortcut);
    object.insert(QStringLiteral("fullShortcut"), fullShortcut);
    object.insert(QStringLiteral("openShortcut"), openShortcut);
    object.insert(QStringLiteral("freezeShortcut"), freezeShortcut);
    return object;
}

ApplicationSettings ApplicationSettings::fromJson(const QJsonObject& object)
{
    ApplicationSettings defaults = createDefault();
    ApplicationSettings settings;

    settings.saveDirectory = object.value(QStringLiteral("saveDirectory")).toString(defaults.saveDirectory);
    settings.fileNamePattern = object.value(QStringLiteral("fileNamePattern")).toString(defaults.fileNamePattern);
    settings.imageFormat = object.value(QStringLiteral("imageFormat")).toString(defaults.imageFormat);
    settings.imageQuality = object.value(QStringLiteral("imageQuality")).toInt(defaults.imageQuality);
    settings.openEditorAfterCapture = object.value(QStringLiteral("openEditorAfterCapture")).toBool(defaults.openEditorAfterCapture);
    settings.copyAfterCapture = object.value(QStringLiteral("copyAfterCapture")).toBool(defaults.copyAfterCapture);
    settings.includeCursor = object.value(QStringLiteral("includeCursor")).toBool(defaults.includeCursor);
    settings.notificationsEnabled = object.value(QStringLiteral("notificationsEnabled")).toBool(defaults.notificationsEnabled);
    settings.startAutomatically = object.value(QStringLiteral("startAutomatically")).toBool(defaults.startAutomatically);
    settings.trayEnabled = object.value(QStringLiteral("trayEnabled")).toBool(defaults.trayEnabled);
    settings.captureDelaySeconds = object.value(QStringLiteral("captureDelaySeconds")).toInt(defaults.captureDelaySeconds);
    settings.theme = object.value(QStringLiteral("theme")).toString(defaults.theme);
    settings.language = object.value(QStringLiteral("language")).toString(defaults.language);
    settings.showSelectionDimensions = object.value(QStringLiteral("showSelectionDimensions")).toBool(defaults.showSelectionDimensions);
    settings.askWhereToSave = object.value(QStringLiteral("askWhereToSave")).toBool(defaults.askWhereToSave);
    settings.annotationWidth = object.value(QStringLiteral("annotationWidth")).toInt(defaults.annotationWidth);
    settings.regionShortcut = object.value(QStringLiteral("regionShortcut")).toString(defaults.regionShortcut);
    settings.windowShortcut = object.value(QStringLiteral("windowShortcut")).toString(defaults.windowShortcut);
    settings.monitorShortcut = object.value(QStringLiteral("monitorShortcut")).toString(defaults.monitorShortcut);
    settings.fullShortcut = object.value(QStringLiteral("fullShortcut")).toString(defaults.fullShortcut);
    settings.openShortcut = object.value(QStringLiteral("openShortcut")).toString(defaults.openShortcut);
    settings.freezeShortcut = object.value(QStringLiteral("freezeShortcut")).toString(defaults.freezeShortcut);

    const QString colorName = object.value(QStringLiteral("annotationColor")).toString(defaults.annotationColor.name(QColor::HexArgb));
    const QColor color(colorName);
    settings.annotationColor = color.isValid() ? color : defaults.annotationColor;

    settings.validate();
    return settings;
}

QString ApplicationSettings::resolveSaveDirectory(const QString& rawDirectory)
{
    return FileNaming::resolveSaveDirectory(rawDirectory);
}

void ApplicationSettings::validate()
{
    saveDirectory = resolveSaveDirectory(saveDirectory);

    fileNamePattern = FileNaming::sanitizeBaseName(fileNamePattern);
    if (fileNamePattern.isEmpty()) {
        fileNamePattern = QStringLiteral("ScreenQueen %Y-%m-%d %H-%M-%S");
    }

    imageFormat = imageFormat.trimmed().toLower();
    if (imageFormat == QStringLiteral("jpg")) {
        imageFormat = QStringLiteral("jpeg");
    }
    if (imageFormat != QStringLiteral("png") && imageFormat != QStringLiteral("jpeg") && imageFormat != QStringLiteral("webp")) {
        imageFormat = QStringLiteral("png");
    }

    imageQuality = qBound(1, imageQuality, 100);
    annotationWidth = qBound(1, annotationWidth, 40);
    captureDelaySeconds = qBound(0, captureDelaySeconds, 60);
    theme = theme.trimmed().toLower();
    if (theme != QStringLiteral("dark") && theme != QStringLiteral("light") && theme != QStringLiteral("system")) {
        theme = QStringLiteral("dark");
    }
    language = language.trimmed();
    if (language != QStringLiteral("pt_BR") && language != QStringLiteral("en_US")) {
        language = QStringLiteral("pt_BR");
    }
    if (!annotationColor.isValid()) {
        annotationColor = QColor(QStringLiteral("#ff3b30"));
    }

    regionShortcut = regionShortcut.trimmed();
    windowShortcut = windowShortcut.trimmed();
    monitorShortcut = monitorShortcut.trimmed();
    fullShortcut = fullShortcut.trimmed();
    openShortcut = openShortcut.trimmed();
    freezeShortcut = freezeShortcut.trimmed();
}

SettingsRepository::SettingsRepository(QString configurationDirectory)
{
    if (configurationDirectory.trimmed().isEmpty()) {
        QString base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        if (base.isEmpty()) {
            base = QDir::homePath() + QStringLiteral("/.config");
        }
        configurationDirectory = base;
    }
    m_configurationDirectory = QDir::cleanPath(configurationDirectory);
    if (!m_configurationDirectory.endsWith(QStringLiteral("/screenqueen"))) {
        m_configurationDirectory += QStringLiteral("/screenqueen");
    }
}

QString SettingsRepository::configurationDirectory() const
{
    return m_configurationDirectory;
}

QString SettingsRepository::configurationFilePath() const
{
    return m_configurationDirectory + QStringLiteral("/config.json");
}

ApplicationSettings SettingsRepository::load(QString* errorMessage) const
{
    const QString path = configurationFilePath();
    QFile file(path);
    if (!file.exists()) {
        return ApplicationSettings::createDefault();
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotReadFile").arg(path, file.errorString());
        }
        return ApplicationSettings::createDefault();
    }

    QJsonParseError parseError {};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.configInvalidAt").arg(path, parseError.errorString());
        }
        return ApplicationSettings::createDefault();
    }

    return ApplicationSettings::fromJson(document.object());
}

bool SettingsRepository::save(const ApplicationSettings& settings, QString* errorMessage) const
{
    QDir().mkpath(m_configurationDirectory);
    QSaveFile file(configurationFilePath());
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotWriteFile").arg(file.fileName(), file.errorString());
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(settings.toJson()).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotWriteFile").arg(file.fileName(), file.errorString());
        }
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (errorMessage != nullptr) {
            *errorMessage = I18n::text("msg.cannotComplete").arg(file.fileName(), file.errorString());
        }
        return false;
    }
    return true;
}
