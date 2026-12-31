#pragma once

#include "core/ApplicationSettings.h"
#include "gui/SettingsWidgets.h"

#include <QObject>
#include <QVector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

class SettingsPanel : public QObject {
    Q_OBJECT

public:
    explicit SettingsPanel(const SettingsRepository& repository, const ApplicationSettings& settings,
                           QWidget* dialogParent, QObject* parent = nullptr);

    QWidget* generalPage() const { return m_generalPage; }
    QWidget* capturePage() const { return m_capturePage; }
    QWidget* storagePage() const { return m_storagePage; }
    QWidget* annotationsPage() const { return m_annotationsPage; }
    QWidget* shortcutsPage() const { return m_shortcutsPage; }

    ApplicationSettings settings() const;
    QString currentThemeSetting() const;
    bool hasUncommittedChanges() const;
    void loadSettings(const ApplicationSettings& settings);
    void applyPreviewTheme(const QString& themeSetting);
    void revertDrafts(const ApplicationSettings& committed);

signals:
    void languageChanged(const QString& language);
    void settingsApplied(const ApplicationSettings& settings);
    void themePreviewChanged(const QString& themeSetting);
    void statusMessageChanged(const QString& message);
    void requestCloseSettings();

public slots:
    void applySettings();
    void saveSettings();
    void resetToDefaults();

    bool saveChanges();

private:
    QWidget* createGeneralPage();
    QWidget* createCapturePage();
    QWidget* createStoragePage();
    QWidget* createAnnotationsPage();
    QWidget* createShortcutsPage();
    QWidget* makeScrollPage(const QString& objectName, QWidget** outContent);
    QWidget* makeSectionHeading(const QString& text, QWidget* parent);
    QWidget* makeSettingRow(const QString& labelText, QWidget* control, QWidget* parent,
                            const QString& subLabel = QString(), bool expandControl = false,
                            QWidget* buddy = nullptr);

    void applyTheme(const QString& themeSetting);
    void loadFieldsFrom(const ApplicationSettings& source);
    void checkShortcutWarning();
    void applyShortcutWarningStyle();
    void updatePreview();
    void updateColorButton();
    void setShortcutStatus(const QString& message, bool isWarning);
    void syncTimerControlsFromSpin(int seconds);
    void syncQualityControlsFromSpin(int quality);
    void browseSaveDirectory();
    void installShortcuts();
    void removeShortcuts();
    void updateSystemDefaultStatus();
    void enableSystemDefault();
    void disableSystemDefault();
    bool collectSettings(ApplicationSettings* settings, QString* errorMessage) const;
    bool persistSettings(const ApplicationSettings& updated, bool showWarnings, QString* autostartError = nullptr);

    SettingsRepository m_repository;
    ApplicationSettings m_settings;
    QColor m_draftColor;
    SettingsThemeColors m_colors;

    QWidget* m_generalPage = nullptr;
    QWidget* m_capturePage = nullptr;
    QWidget* m_storagePage = nullptr;
    QWidget* m_annotationsPage = nullptr;
    QWidget* m_shortcutsPage = nullptr;

    QVector<ToggleSwitch*> m_toggleSwitches;
    QVector<KeycapBadgeRow*> m_themedKeycaps;

    ThemeSegmentControl* m_themeControl = nullptr;
    QLineEdit* m_saveDirectoryEdit = nullptr;
    QLineEdit* m_fileNamePatternEdit = nullptr;
    QLabel* m_previewLabel = nullptr;
    QComboBox* m_imageFormatCombo = nullptr;
    QComboBox* m_languageCombo = nullptr;
    QComboBox* m_qualityCombo = nullptr;
    QSpinBox* m_qualitySpin = nullptr;
    QComboBox* m_timerCombo = nullptr;
    QSpinBox* m_captureDelaySpin = nullptr;
    QCheckBox* m_includeCursorCheck = nullptr;
    QCheckBox* m_copyAfterCaptureCheck = nullptr;
    QCheckBox* m_openEditorCheck = nullptr;
    QCheckBox* m_showDimensionsCheck = nullptr;
    QCheckBox* m_askWhereToSaveCheck = nullptr;
    QCheckBox* m_notificationsCheck = nullptr;
    QCheckBox* m_startAutomaticallyCheck = nullptr;
    QCheckBox* m_trayCheck = nullptr;
    QToolButton* m_colorButton = nullptr;
    QLabel* m_colorHexLabel = nullptr;
    QWidget* m_folderIconWidget = nullptr;
    QSpinBox* m_annotationWidthSpin = nullptr;
    QLineEdit* m_regionShortcutEdit = nullptr;
    QLineEdit* m_windowShortcutEdit = nullptr;
    QLineEdit* m_monitorShortcutEdit = nullptr;
    QLineEdit* m_fullShortcutEdit = nullptr;
    QLineEdit* m_openShortcutEdit = nullptr;
    QLineEdit* m_freezeShortcutEdit = nullptr;
    QLabel* m_shortcutStatusLabel = nullptr;
    QLabel* m_systemDefaultStatusLabel = nullptr;
    QPushButton* m_enableSystemDefaultButton = nullptr;
    QPushButton* m_restoreSystemDefaultButton = nullptr;
    QWidget* m_dialogParent = nullptr;
    bool m_updatingSyncedControls = false;
    bool m_suppressFieldSignals = false;
    bool m_shortcutWarningActive = false;
    QString m_shortcutWarningMessage;
};
