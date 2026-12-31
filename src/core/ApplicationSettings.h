#pragma once

#include <QColor>
#include <QJsonObject>
#include <QString>

struct ApplicationSettings {
    QString saveDirectory;
    QString fileNamePattern = QStringLiteral("ScreenQueen %Y-%m-%d %H-%M-%S");
    QString imageFormat = QStringLiteral("png");
    int imageQuality = 92;

    bool openEditorAfterCapture = true;
    bool copyAfterCapture = true;
    bool includeCursor = false;
    bool notificationsEnabled = true;
    bool startAutomatically = false;
    bool trayEnabled = true;
    int captureDelaySeconds = 0;
    QString theme = QStringLiteral("dark");
    QString language = QStringLiteral("pt_BR");
    bool showSelectionDimensions = true;
    bool askWhereToSave = false;

    QColor annotationColor { QStringLiteral("#ff3b30") };
    int annotationWidth = 4;

    QString regionShortcut = QStringLiteral("Ctrl+Shift+1");
    QString windowShortcut = QStringLiteral("Ctrl+Shift+W");
    QString monitorShortcut = QStringLiteral("Ctrl+Shift+3");
    QString fullShortcut = QStringLiteral("Ctrl+Shift+4");
    QString openShortcut = QStringLiteral("Ctrl+Shift+0");
    QString freezeShortcut = QStringLiteral("F9");

    static ApplicationSettings createDefault();
    static QString resolveSaveDirectory(const QString& rawDirectory);
    QJsonObject toJson() const;
    static ApplicationSettings fromJson(const QJsonObject& object);
    void validate();
};

class SettingsRepository {
public:
    explicit SettingsRepository(QString configurationDirectory = QString());

    QString configurationDirectory() const;
    QString configurationFilePath() const;

    ApplicationSettings load(QString* errorMessage = nullptr) const;
    bool save(const ApplicationSettings& settings, QString* errorMessage = nullptr) const;

private:
    QString m_configurationDirectory;
};
