#pragma once

#include "core/ApplicationSettings.h"
#include "core/CaptureService.h"
#include "gui/SettingsWidgets.h"

#include <QVector>
#include <QWidget>

class QCloseEvent;
class QDialogButtonBox;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class SettingsPanel;

class ControlWindow : public QWidget {
    Q_OBJECT

public:
    explicit ControlWindow(const ApplicationSettings& settings, const QString& statusMessage = QString(),
                           const SettingsRepository& repository = SettingsRepository(),
                           QWidget* parent = nullptr);

    void updateSettings(const ApplicationSettings& settings);
    ApplicationSettings settings() const { return m_settings; }
    void setCloseHidesToTray(bool hideInsteadOfQuit);

    enum class Page {
        Capture = 0,
        General = 1,
        CaptureSettings = 2,
        Storage = 3,
        Shortcuts = 4,
        Annotations = 5,
        About = 6,
    };
    Q_ENUM(Page)

    void navigateToPage(Page page);

signals:
    void captureRequested(CaptureMode mode);
    void settingsApplied(const ApplicationSettings& settings);
    void quitRequested();

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    bool confirmDraftDiscard();

private:
    void createInterface(const QString& statusMessage);
    void rebuildInterfaceForLanguage();
    void createInterfaceBody(const QString& statusMessage);
    QWidget* createCapturePage(const QString& statusMessage);
    QWidget* createAboutPage();
    QWidget* makeSectionHeading(const QString& text, QWidget* parent);
    QWidget* makeInfoRow(const QString& labelText, QWidget* control, QWidget* parent,
                         bool expandControl = false, QWidget* buddy = nullptr);
    void applyTheme(const QString& themeSetting);
    void refreshContent();
    void openCapturesFolder();
    bool isSettingsPage(Page page) const;

    QString m_lastStatusMessage;
    SettingsRepository m_repository;
    ApplicationSettings m_settings;
    SettingsThemeColors m_colors;

    QWidget* m_chromeRoot = nullptr;
    SettingsTitleBar* m_titleBar = nullptr;
    QLabel* m_pageTitleLabel = nullptr;
    QLabel* m_footerStatusLabel = nullptr;
    QStackedWidget* m_stack = nullptr;
    QVector<QPair<Page, SidebarNavButton*>> m_navButtons;
    Page m_currentPageIndex = Page::Capture;
    bool m_closeHidesToTray = false;
    bool m_hadUnsavedDraftsOnLeave = false;

    SettingsPanel* m_settingsPanel = nullptr;
    QDialogButtonBox* m_settingsActionButtons = nullptr;

    QWidget* m_statusBanner = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_regionButton = nullptr;
    QPushButton* m_windowButton = nullptr;
    QPushButton* m_monitorButton = nullptr;
    QPushButton* m_screenButton = nullptr;
    QPushButton* m_fullButton = nullptr;
    QPushButton* m_scrollingButton = nullptr;
    QPushButton* m_freezeButton = nullptr;
    QVector<QPushButton*> m_modeButtons;
    QLineEdit* m_folderPathEdit = nullptr;
    QLabel* m_formatSummaryLabel = nullptr;
    QLabel* m_behaviorSummaryLabel = nullptr;
    QPushButton* m_quickCaptureButton = nullptr;
};
