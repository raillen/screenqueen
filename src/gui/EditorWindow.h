#pragma once

#include "core/ApplicationSettings.h"
#include "core/ImageStyling.h"
#include "gui/OverlayToolbar.h"
#include "gui/SettingsWidgets.h"

#include <QImage>
#include <QMainWindow>
#include <QPair>
#include <QVector>

class AnnotationCanvas;
class QAction;
class QCheckBox;
class QCloseEvent;
class QEvent;
class QLabel;
class QMenuBar;
class QSpinBox;
class QToolButton;
class QTimer;
class QComboBox;
class QSlider;
class QLineEdit;

class EditorWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit EditorWindow(const QImage& image, const QString& initialPath,
                          const ApplicationSettings& settings, bool pendingCapture,
                          QWidget* parent = nullptr);

    QString currentFilePath() const;

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void createInterface();
    QWidget* createStylingPanel();
    void applyColorAdjustmentsLive();
    void previewColorAdjustment();
    void commitColorAdjustment();
    void rebuildAestheticCombo(const QString& selectedId = QString());
    void applySelectedAesthetic();
    void saveCurrentAsPreset();
    void saveColorPreset();
    void applySavedColorPreset(int index);
    void updateStylePreviewLabel();
    void createActions();
    void applyTheme(const QString& themeSetting);
    void refreshActionIcons();
    void updateTitle();
    void updateActions();
    void updateColorButton();
    void updateCursorHint();

    bool saveToPath(const QString& path, QString* errorMessage);
    bool saveRequested(bool saveAs);
    QString chooseSavePath();
    QString suggestedPath() const;

    AnnotationCanvas* m_canvas = nullptr;
    ApplicationSettings m_settings;
    SettingsThemeColors m_colors;
    SettingsTitleBar* m_titleBar = nullptr;
    QMenuBar* m_menuBar = nullptr;
    QString m_currentPath;
    bool m_dirty = false;

    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_saveAsAction = nullptr;
    QAction* m_copyAction = nullptr;
    QAction* m_fitAction = nullptr;
    QAction* m_zoomInAction = nullptr;
    QAction* m_zoomOutAction = nullptr;
    QVector<QPair<QAction*, OverlayIconKind>> m_actionIcons;
    QLabel* m_hintLabel = nullptr;
    QLabel* m_zoomLabel = nullptr;
    QToolButton* m_colorButton = nullptr;
    QToolButton* m_saveToolButton = nullptr;
    QSpinBox* m_widthSpin = nullptr;
    QCheckBox* m_fillShapesCheck = nullptr;
    QAction* m_penToolAction = nullptr;
    QAction* m_cropToolAction = nullptr;

    // Painel de correção de cor + presets estéticos
    QComboBox* m_colorPresetCombo = nullptr;
    QComboBox* m_aestheticCombo = nullptr;
    QSlider* m_exposureSlider = nullptr;
    QSlider* m_contrastSlider = nullptr;
    QSlider* m_saturationSlider = nullptr;
    QSlider* m_sharpnessSlider = nullptr;
    QSlider* m_temperatureSlider = nullptr;
    QLabel* m_stylePreviewLabel = nullptr;
    QLabel* m_exposureValue = nullptr;
    QLabel* m_contrastValue = nullptr;
    QLabel* m_saturationValue = nullptr;
    QLabel* m_sharpnessValue = nullptr;
    QLabel* m_temperatureValue = nullptr;
    QTimer* m_colorCommitTimer = nullptr;
    ColorAdjustment m_committedColorAdjustment;
    QImage m_cleanColorSourceImage;
    ColorAdjustment m_previewStartAdjustment;
    bool m_colorAdjustingImage = false;
    AestheticPreset m_activeAesthetic;
    bool m_stylingUpdating = false;
};
