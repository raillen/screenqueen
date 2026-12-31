#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QMessageBox>
#include <QPushButton>
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;

enum class SettingsIconKind {
    Gear,
    Camera,
    Keyboard,
    Save,
    Pen,
    Info,
    Folder,
    Region,
    Window,
    Monitor,
    FocusedScreen,
    AllScreens,
    ChevronRight,
    Minimize,
    Maximize,
    Restore,
    Close,
};

struct SettingsThemeColors {
    bool isLight = false;
    QString titleBarBackground;
    QString sidebarBackground;
    QString contentBackground;
    QString footerBackground;
    QString surface;
    QString surfaceHover;
    QString border;
    QString borderStrong;
    QString textPrimary;
    QString textSecondary;
    QString textMuted;
    QString accent;
    QString accentHover;
    QString accentText;
    QString indicatorBar;
    QString navActiveBackground;
};

namespace SettingsTheme {

bool resolveIsLight(const QString& themeSetting);
SettingsThemeColors colorsForTheme(bool isLight);
QString buildStyleSheet(const SettingsThemeColors& colors);
QString buildEditorStyleSheet(const SettingsThemeColors& colors);
void paintIcon(QPainter& painter, const QRectF& rectangle, SettingsIconKind kind, const QColor& color);
QWidget* createAboutCard(const QString& configPath, const QString& extraDescription, QWidget* parent);
void installFramelessResizeSupport(QWidget* window);
QMessageBox::StandardButton showPlainMessage(
    QWidget* parent, QMessageBox::Icon icon, const QString& title, const QString& text,
    QMessageBox::StandardButtons buttons = QMessageBox::Ok,
    QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);

} // namespace SettingsTheme

class ThemedCheckBox : public QCheckBox {
    Q_OBJECT

public:
    explicit ThemedCheckBox(const QString& text, QWidget* parent = nullptr);

    void setThemeColors(const SettingsThemeColors& colors);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    SettingsThemeColors m_colors;
    bool m_hovered = false;
};

class ToggleSwitch : public QCheckBox {
    Q_OBJECT

public:
    explicit ToggleSwitch(QWidget* parent = nullptr);

    void setThemeColors(const SettingsThemeColors& colors);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    SettingsThemeColors m_colors;
    bool m_hovered = false;
};

class ThemeSegmentControl : public QWidget {
    Q_OBJECT

public:
    explicit ThemeSegmentControl(QWidget* parent = nullptr);

    QString currentTheme() const;
    void setCurrentTheme(const QString& theme);
    void setThemeColors(const SettingsThemeColors& colors);

signals:
    void themeChanged(const QString& theme);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_theme = QStringLiteral("dark");
    SettingsThemeColors m_colors;
    QVector<QPair<QString, QPushButton*>> m_buttons;
};

class KeycapBadgeRow : public QWidget {
    Q_OBJECT

public:
    explicit KeycapBadgeRow(QWidget* parent = nullptr);

    void setShortcut(const QString& shortcut);
    void setInteractive(bool interactive);
    void setThemeColors(const SettingsThemeColors& colors);

signals:
    void clicked();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void rebuildChips();

    QString m_shortcut;
    bool m_interactive = false;
    bool m_pressedInside = false;
    SettingsThemeColors m_colors;
};

class SidebarNavButton : public QPushButton {
    Q_OBJECT

public:
    SidebarNavButton(SettingsIconKind iconKind, const QString& label, QWidget* parent = nullptr);

    void setActive(bool active);
    void setThemeColors(const SettingsThemeColors& colors);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    SettingsIconKind m_iconKind;
    bool m_active = false;
    bool m_hovered = false;
    SettingsThemeColors m_colors;
};

class SettingsComboBox : public QComboBox {
    Q_OBJECT

public:
    explicit SettingsComboBox(QWidget* parent = nullptr);

    void setThemeColors(const SettingsThemeColors& colors);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    SettingsThemeColors m_colors;
};

class SettingsTitleBar : public QWidget {
    Q_OBJECT

public:
    explicit SettingsTitleBar(const QString& title, QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setThemeColors(const SettingsThemeColors& colors);
    void setMaximizedState(bool maximized);

signals:
    void minimizeRequested();
    void maximizeToggleRequested();
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    QWidget* m_appIconWidget = nullptr;
    QLabel* m_titleLabel = nullptr;
    QPushButton* m_minimizeButton = nullptr;
    QPushButton* m_maximizeButton = nullptr;
    QPushButton* m_closeButton = nullptr;
    SettingsThemeColors m_colors;
};
