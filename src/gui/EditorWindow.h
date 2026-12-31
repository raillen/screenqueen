#pragma once

#include "core/ApplicationSettings.h"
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
};
