#include "gui/SettingsWidgets.h"
#include "core/I18n.h"

#include "gui/OverlayToolbar.h"

#include <QApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPointer>
#include <QCursor>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace {

constexpr int kToggleWidth = 38;
constexpr int kToggleHeight = 20;
constexpr int kTitleBarHeight = 44;

QString displayToken(const QString& token)
{
    const QString trimmed = token.trimmed();
    if (trimmed.compare(QStringLiteral("Print"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("Print Screen");
    }
    return trimmed;
}

class WindowChromeButton : public QPushButton {
public:
    WindowChromeButton(SettingsIconKind iconKind, bool isClose, QWidget* parent = nullptr)
        : QPushButton(parent)
        , m_iconKind(iconKind)
        , m_isClose(isClose)
    {
        setFixedSize(36, 32);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setFlat(true);
    }

    void setIconKind(SettingsIconKind kind)
    {
        if (m_iconKind == kind) {
            return;
        }
        m_iconKind = kind;
        update();
    }

    void setThemeColors(const SettingsThemeColors& colors)
    {
        m_colors = colors;
        update();
    }

protected:
    void enterEvent(QEnterEvent* event) override
    {
        m_hovered = true;
        update();
        QPushButton::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        m_hovered = false;
        update();
        QPushButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        if (m_hovered) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_isClose ? QColor(QStringLiteral("#c42b1c"))
                                       : (m_colors.isLight ? QColor(0, 0, 0, 16) : QColor(255, 255, 255, 16)));
            painter.drawRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 6.0, 6.0);
        }
        if (hasFocus()) {
            painter.setPen(QPen(QColor(m_colors.accent), 1.0, Qt::DotLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 6.0, 6.0);
        }

        const QColor iconColor = (m_hovered && m_isClose) ? QColor(Qt::white) : QColor(m_colors.textSecondary);
        const QRectF iconRect((width() - 12.0) / 2.0, (height() - 12.0) / 2.0, 12.0, 12.0);
        SettingsTheme::paintIcon(painter, iconRect, m_iconKind, iconColor);
    }

private:
    SettingsIconKind m_iconKind;
    bool m_isClose;
    bool m_hovered = false;
    SettingsThemeColors m_colors;
};

class AppIconWidget : public QWidget {
public:
    explicit AppIconWidget(QWidget* parent) : QWidget(parent) { setFixedSize(18, 18); }

    void setColor(const QColor& color)
    {
        if (m_color == color) {
            return;
        }
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QImage crown(QStringLiteral(":/icons/screenqueen-mark-white.png"));
        if (crown.isNull()) {
            return;
        }
        QPainter iconPainter(&crown);
        iconPainter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        iconPainter.fillRect(crown.rect(), m_color);
        iconPainter.end();

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(QRectF(rect()), crown, QRectF(crown.rect()));
    }

private:
    QColor m_color { QStringLiteral("#95a6d9") };
};

class RadioOptionButton : public QPushButton {
public:
    explicit RadioOptionButton(const QString& label, QWidget* parent = nullptr)
        : QPushButton(label, parent)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setCheckable(true);
        QFont font = this->font();
        font.setPixelSize(12);
        setFont(font);
        const QFontMetrics metrics(font);
        setFixedSize(22 + metrics.horizontalAdvance(label) + 12, 26);
    }

    void setSelected(bool selected)
    {
        setChecked(selected);
        update();
    }

    void setThemeColors(const SettingsThemeColors& colors)
    {
        m_colors = colors;
        update();
    }

protected:
    void enterEvent(QEnterEvent* event) override
    {
        m_hovered = true;
        update();
        QPushButton::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        m_hovered = false;
        update();
        QPushButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        if (isChecked()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_colors.isLight ? QColor(0, 0, 0, 14) : QColor(255, 255, 255, 22));
            painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
        } else if (m_hovered) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_colors.isLight ? QColor(0, 0, 0, 8) : QColor(255, 255, 255, 10));
            painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
        }
        if (hasFocus()) {
            painter.setPen(QPen(QColor(m_colors.accent), 1.0, Qt::DotLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
        }

        const QPointF circleCenter(13.0, height() / 2.0);
        painter.setPen(QPen(isChecked() ? QColor(m_colors.accent) : QColor(m_colors.borderStrong), 1.3));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(circleCenter, 5.2, 5.2);
        if (isChecked()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(m_colors.accent));
            painter.drawEllipse(circleCenter, 2.7, 2.7);
        }

        painter.setFont(font());
        painter.setPen(QColor(isChecked() ? m_colors.textPrimary : m_colors.textSecondary));
        painter.drawText(QRectF(23.0, 0.0, width() - 26.0, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    SettingsThemeColors m_colors;
    bool m_hovered = false;
};

} // namespace

namespace SettingsTheme {

bool resolveIsLight(const QString& themeSetting)
{
    const QString normalized = themeSetting.trimmed().toLower();
    if (normalized == QStringLiteral("light")) {
        return true;
    }
    if (normalized == QStringLiteral("system") && qApp != nullptr) {
        return qApp->palette().color(QPalette::Window).lightnessF() > 0.55;
    }
    return false;
}

SettingsThemeColors colorsForTheme(bool isLight)
{
    if (isLight) {
        return {
            true,
            QStringLiteral("#eceff4"),
            QStringLiteral("#f2f4f8"),
            QStringLiteral("#f9fafc"),
            QStringLiteral("#eef1f6"),
            QStringLiteral("#ffffff"),
            QStringLiteral("#edf0f5"),
            QStringLiteral("#d8dde6"),
            QStringLiteral("#b8c0cf"),
            QStringLiteral("#181b22"),
            QStringLiteral("#4b5362"),
            QStringLiteral("#525a69"),
            QStringLiteral("#4c61bc"),
            QStringLiteral("#3d51a8"),
            QStringLiteral("#ffffff"),
            QStringLiteral("#4c61bc"),
            QStringLiteral("#e2e7f2"),
        };
    }

    return {
        false,
        QStringLiteral("#181a20"),
        QStringLiteral("#1c1f26"),
        QStringLiteral("#23262d"),
        QStringLiteral("#1b1d23"),
        QStringLiteral("#2d313a"),
        QStringLiteral("#363b46"),
        QStringLiteral("#323640"),
        QStringLiteral("#4c5261"),
        QStringLiteral("#eef1f6"),
        QStringLiteral("#c8ceda"),
        QStringLiteral("#9ca5b6"),
        QStringLiteral("#95a6d9"),
        QStringLiteral("#a8b7e3"),
        QStringLiteral("#14171e"),
        QStringLiteral("#7f94d6"),
        QStringLiteral("#2f3440"),
    };
}

QString buildStyleSheet(const SettingsThemeColors& colors)
{
    return QStringLiteral(
        "QWidget#settingsChromeRoot {"
        "  background: %1;"
        "  border: 1px solid %2;"
        "}"
        "QWidget#settingsSidebar { background: %3; border-right: 1px solid %2; }"
        "QWidget#settingsContentPane { background: %1; }"
        "QWidget#settingsFooter { background: %4; border-top: 1px solid %2; }"
        "QScrollArea[settingsScroll=\"true\"], QWidget#settingsScrollContent,"
        "QScrollArea[settingsScroll=\"true\"] > QWidget > QWidget { background: transparent; border: none; }"
        "QScrollBar:vertical { background: transparent; width: 6px; margin: 4px 6px 4px 0px; }"
        "QScrollBar::handle:vertical { background: %5; border-radius: 3px; min-height: 36px; }"
        "QScrollBar::handle:vertical:hover { background: %6; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"
        "QLabel#pageTitleLabel { color: %7; font-size: 19px; font-weight: 600; background: transparent; }"
        "QLabel#sectionHeading { color: %7; font-size: 13px; font-weight: 600; background: transparent; }"
        "QLabel#rowLabel, QLabel#systemDefaultStatusLabel { color: %8; font-size: 13px; background: transparent; }"
        "QLabel#mutedNote { color: %6; font-size: 11.5px; background: transparent; }"
        "QLabel#footerStatusLabel { color: %6; font-size: 12px; background: transparent; }"
        "QFrame#headerDivider { background: %2; max-height: 1px; min-height: 1px; border: none; }"
        "QLineEdit {"
        "  background: %9; color: %7; border: 1px solid %2; border-radius: 6px;"
        "  padding: 5px 9px; font-size: 12.5px; selection-background-color: %10; selection-color: %11;"
        "}"
        "QLineEdit:focus { border: 1px solid %10; }"
        "QComboBox {"
        "  background: %9; color: %7; border: 1px solid %2; border-radius: 6px;"
        "  padding: 5px 26px 5px 10px; font-size: 12.5px; min-height: 20px;"
        "}"
        "QComboBox:hover { background: %12; border-color: %5; }"
        "QComboBox:focus { border: 1px solid %10; }"
        "QComboBox:disabled { color: %6; background: %1; border-color: %2; }"
        "QComboBox::drop-down { border: none; width: 22px; }"
        "QComboBox::down-arrow { image: none; width: 0px; height: 0px; }"
        "QComboBox QAbstractItemView {"
        "  background: %1; color: %7; border: 1px solid %5; border-radius: 6px;"
        "  selection-background-color: %13; selection-color: %7; outline: none; padding: 4px;"
        "}"
        "QSpinBox {"
        "  background: %9; color: %7; border: 1px solid %2; border-radius: 6px;"
        "  padding: 4px 8px; font-size: 12.5px; min-height: 20px;"
        "}"
        "QSpinBox::up-button, QSpinBox::down-button { width: 0px; height: 0px; border: none; }"
        "QSpinBox:hover { background: %12; border-color: %5; }"
        "QSpinBox:focus { border: 1px solid %10; }"
        "QSpinBox:disabled { color: %6; background: %1; border-color: %2; }"
        "QPushButton#secondaryActionButton, QPushButton[buttonRole=\"secondary\"] {"
        "  background: %9; color: %7; border: 1px solid %2; border-radius: 6px;"
        "  padding: 5px 12px; font-size: 12.5px; font-weight: 500;"
        "}"
        "QPushButton#secondaryActionButton:hover, QPushButton[buttonRole=\"secondary\"]:hover {"
        "  background: %12; border-color: %5;"
        "}"
        "QPushButton#secondaryActionButton:focus, QPushButton[buttonRole=\"secondary\"]:focus {"
        "  border: 1px solid %10;"
        "}"
        "QPushButton#secondaryActionButton:disabled, QPushButton[buttonRole=\"secondary\"]:disabled {"
        "  color: %6; background: %1; border-color: %2;"
        "}"
        "QPushButton#ghostFooterButton, QPushButton[buttonRole=\"ghost\"] {"
        "  background: transparent; color: %8; border: 1px solid transparent; border-radius: 6px;"
        "  padding: 6px 12px; font-size: 12.5px; font-weight: 500;"
        "}"
        "QPushButton#ghostFooterButton:hover, QPushButton[buttonRole=\"ghost\"]:hover {"
        "  color: %7; background: %12;"
        "}"
        "QPushButton#ghostFooterButton:focus, QPushButton[buttonRole=\"ghost\"]:focus {"
        "  border: 1px solid %10; color: %7;"
        "}"
        "QPushButton#primaryFooterButton, QPushButton[buttonRole=\"primary\"] {"
        "  background: %10; color: %11; border: 1px solid transparent; border-radius: 6px;"
        "  padding: 6px 16px; font-size: 12.5px; font-weight: 600;"
        "}"
        "QPushButton#primaryFooterButton:hover, QPushButton[buttonRole=\"primary\"]:hover {"
        "  background: %14;"
        "}"
        "QPushButton#primaryFooterButton:focus, QPushButton[buttonRole=\"primary\"]:focus {"
        "  border: 1px solid %7;"
        "}"
        "QWidget#folderPickerPill, QWidget#sessionFolderPill {"
        "  background: %9; border: 1px solid %2; border-radius: 6px;"
        "}"
        "QLineEdit#saveDirectoryEdit {"
        "  background: transparent; border: none; padding: 5px 4px; font-size: 12px; color: %7;"
        "}"
        "QLineEdit#saveDirectoryEdit:focus { border: none; border-bottom: 1px solid %10; }"
        "QPushButton#folderChangeButton {"
        "  background: transparent; color: %7; border: 1px solid transparent; border-left: 1px solid %2;"
        "  border-top-right-radius: 6px; border-bottom-right-radius: 6px;"
        "  padding: 5px 12px; font-size: 12px; font-weight: 500;"
        "}"
        "QPushButton#folderChangeButton:hover { background: %12; }"
        "QPushButton#folderChangeButton:focus { border: 1px solid %10; color: %7; }"
        "QToolButton:focus { border: 1px solid %10; border-radius: 5px; }"
        "QWidget#infoCard {"
        "  background: %9; border: 1px solid %2; border-radius: 8px;"
        "}"
        "QWidget#statusBanner {"
        "  background: %15; border: 1px solid %16; border-radius: 8px;"
        "}"
        "QLabel#statusBannerLabel { color: %17; font-size: 12px; background: transparent; }"
        "QLabel#sessionValueLabel { color: %7; font-size: 12.5px; background: transparent; }")
        .arg(colors.contentBackground,
             colors.border,
             colors.sidebarBackground,
             colors.footerBackground,
             colors.borderStrong,
             colors.textMuted,
             colors.textPrimary,
             colors.textSecondary,
             colors.surface,
             colors.accent,
             colors.accentText,
             colors.surfaceHover,
             colors.navActiveBackground,
             colors.accentHover,
             colors.isLight ? QStringLiteral("#fef3c7") : QStringLiteral("#302819"),
             colors.isLight ? QStringLiteral("#e5c07b") : QStringLiteral("#6a5123"),
             colors.isLight ? QStringLiteral("#92400e") : QStringLiteral("#f3c877"));
}

QString buildEditorStyleSheet(const SettingsThemeColors& colors)
{
    return QStringLiteral(
        "QMainWindow#editorWindow { background: %1; border: 1px solid %3; }"
        "QWidget#editorHeaderChrome { background: %2; border-bottom: 1px solid %3; }"
        "QMenuBar#editorMenuBar {"
        "  background: %2; color: %4; border: none; padding: 2px 10px; font-size: 12.5px;"
        "}"
        "QMenuBar#editorMenuBar::item {"
        "  background: transparent; padding: 4px 10px; border-radius: 5px; margin: 2px 1px;"
        "}"
        "QMenuBar#editorMenuBar::item:selected, QMenuBar#editorMenuBar::item:pressed {"
        "  background: %5; color: %6;"
        "}"
        "QMenu[editorMenu=\"true\"] {"
        "  background: %7; color: %6; border: 1px solid %8; border-radius: 8px; padding: 4px;"
        "}"
        "QMenu[editorMenu=\"true\"]::item { padding: 6px 24px 6px 12px; border-radius: 5px; font-size: 12.5px; }"
        "QMenu[editorMenu=\"true\"]::item:selected { background: %5; color: %6; }"
        "QMenu[editorMenu=\"true\"]::item:disabled { color: %9; }"
        "QMenu[editorMenu=\"true\"]::separator { height: 1px; background: %3; margin: 4px 8px; }"
        "QToolBar#toolsToolBar, QToolBar#actionsToolBar {"
        "  background: %7; border: none; border-bottom: 1px solid %3;"
        "  spacing: 3px; padding: 5px 10px;"
        "}"
        "QToolBar#toolsToolBar::separator, QToolBar#actionsToolBar::separator {"
        "  width: 1px; background: %3; margin: 5px 6px;"
        "}"
        "QToolBar#toolsToolBar QToolButton, QToolBar#actionsToolBar QToolButton {"
        "  background: transparent; color: %4; border: 1px solid transparent;"
        "  border-radius: 6px; padding: 5px 8px; font-size: 12px; font-weight: 500;"
        "}"
        "QToolBar#toolsToolBar QToolButton:hover, QToolBar#actionsToolBar QToolButton:hover {"
        "  background: %10; color: %6;"
        "}"
        "QToolBar#toolsToolBar QToolButton:focus, QToolBar#actionsToolBar QToolButton:focus {"
        "  border: 1px solid %11;"
        "}"
        "QToolBar#toolsToolBar QToolButton:checked {"
        "  background: %5; color: %6; border: 1px solid %8;"
        "}"
        "QToolBar#toolsToolBar QToolButton:disabled, QToolBar#actionsToolBar QToolButton:disabled {"
        "  color: %9;"
        "}"
        "QToolBar#toolsToolBar QToolButton#qt_toolbar_ext_button,"
        "QToolBar#actionsToolBar QToolButton#qt_toolbar_ext_button {"
        "  background: %14; color: %6; border: 1px solid %3; border-radius: 5px; padding: 2px;"
        "}"
        "QToolBar#actionsToolBar QToolButton#editorPrimaryActionButton {"
        "  background: %11; color: %12; border: 1px solid transparent; font-weight: 600; padding: 5px 12px;"
        "}"
        "QToolBar#actionsToolBar QToolButton#editorPrimaryActionButton:hover {"
        "  background: %13;"
        "}"
        "QToolBar#actionsToolBar QToolButton#editorPrimaryActionButton:focus {"
        "  border: 1px solid %6;"
        "}"
        "QLabel#editorToolbarLabel { color: %9; font-size: 12px; background: transparent; }"
        "QComboBox { background: %14; color: %4; border: 1px solid %3; border-radius: 6px; padding: 4px 8px; font-size: 12px; min-height: 20px; }QComboBox:hover { border-color: %8; }QComboBox QAbstractItemView { background: %7; color: %4; border: 1px solid %8; selection-background-color: %5; selection-color: %6; }QSpinBox#editorWidthSpin {"
        "  background: %14; color: %6; border: 1px solid %3; border-radius: 6px;"
        "  padding: 3px 6px; font-size: 12px; min-height: 20px;"
        "}"
        "QSpinBox#editorWidthSpin::up-button, QSpinBox#editorWidthSpin::down-button { width: 0px; border: none; }"
        "QSpinBox#editorWidthSpin:hover { border-color: %8; }"
        "QSpinBox#editorWidthSpin:focus { border: 1px solid %11; }"
        "QCheckBox#fillShapesCheck { color: %4; font-size: 12px; spacing: 6px; padding: 0px 6px; }"
        "QStatusBar#editorStatusBar {"
        "  background: %15; color: %9; border-top: 1px solid %3; font-size: 12px; padding: 2px 10px;"
        "}"
        "QStatusBar#editorStatusBar::item { border: none; }"
        "QLabel#editorStatusLabel { color: %9; font-size: 12px; background: transparent; }"
        "QWidget#stylingSidePanel { background: %7; border-left: 1px solid %3; }"
        "QWidget#stylingSidePanel QLabel { color: %6; background: transparent; font-size: 12px; }"
        "QWidget#stylingSidePanel QLabel#stylePreviewHint { color: %9; font-size: 11.5px; }"
        "QWidget#stylingSidePanel QPushButton {"
        "  background: %14; color: %6; border: 1px solid %3; border-radius: 6px;"
        "  padding: 6px 10px; font-size: 12px; font-weight: 500;"
        "}"
        "QWidget#stylingSidePanel QPushButton:hover { background: %10; border-color: %8; }"
        "QWidget#stylingSidePanel QPushButton:pressed { background: %5; }"
        "QWidget#stylingSidePanel QPushButton#applyAestheticButton {"
        "  background: %11; color: %12; border-color: transparent; font-weight: 600;"
        "}"
        "QWidget#stylingSidePanel QPushButton#applyAestheticButton:hover { background: %13; }"
        "QWidget#stylingSidePanel QSlider::groove:horizontal { background: %3; height: 4px; border-radius: 2px; }"
        "QWidget#stylingSidePanel QSlider::sub-page:horizontal { background: %11; height: 4px; border-radius: 2px; }"
        "QWidget#stylingSidePanel QSlider::handle:horizontal {"
        "  background: %6; border: 1px solid %11; width: 12px; margin: -5px 0; border-radius: 6px;"
        "}")
        .arg(colors.contentBackground,
             colors.titleBarBackground,
             colors.border,
             colors.textSecondary,
             colors.navActiveBackground,
             colors.textPrimary,
             colors.sidebarBackground,
             colors.borderStrong,
             colors.textMuted,
             colors.surfaceHover,
             colors.accent,
             colors.accentText,
             colors.accentHover,
             colors.surface,
             colors.footerBackground);
}

QWidget* createAboutCard(const QString& configPath, const QString& extraDescription, QWidget* parent)
{
    auto* card = new QWidget(parent);
    card->setObjectName(QStringLiteral("infoCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 18, 20, 18);
    cardLayout->setSpacing(8);

    auto* nameLabel = new QLabel(I18n::text("app.versionLabel"), card);
    nameLabel->setObjectName(QStringLiteral("pageTitleLabel"));
    cardLayout->addWidget(nameLabel);

    auto* descLabel = new QLabel(extraDescription, card);
    descLabel->setObjectName(QStringLiteral("rowLabel"));
    descLabel->setWordWrap(true);
    cardLayout->addWidget(descLabel);

    auto* stackLabel = new QLabel(
        QStringLiteral("C++20 · Qt 6 · grim · slurp · niri msg · Licença MIT"), card);
    stackLabel->setObjectName(QStringLiteral("mutedNote"));
    cardLayout->addWidget(stackLabel);

    auto* pathLabel = new QLabel(I18n::text("app.configPath").arg(configPath), card);
    pathLabel->setObjectName(QStringLiteral("mutedNote"));
    pathLabel->setTextFormat(Qt::PlainText);
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cardLayout->addWidget(pathLabel);

    return card;
}

void installFramelessResizeSupport(QWidget* window)
{
    if (window == nullptr) {
        return;
    }

    class ResizeEdgeWidget : public QWidget {
    public:
        ResizeEdgeWidget(QWidget* target, Qt::Edges edges, Qt::CursorShape cursorShape)
            : QWidget(target)
            , m_target(target)
            , m_edges(edges)
        {
            setFocusPolicy(Qt::NoFocus);
            setCursor(cursorShape);
            setAttribute(Qt::WA_NoSystemBackground, true);
            setAutoFillBackground(false);
        }

        Qt::Edges edges() const { return m_edges; }

    protected:
        void leaveEvent(QEvent* event) override
        {
            if (m_target != nullptr) {
                m_target->unsetCursor();
            }
            QWidget::leaveEvent(event);
        }

        void mousePressEvent(QMouseEvent* event) override
        {
            if (event->button() == Qt::LeftButton && m_target != nullptr
                && m_target->windowHandle() != nullptr
                && !m_target->isMaximized() && !m_target->isFullScreen()) {
                // Consume the press even when the platform refuses system resize:
                // it must never fall through to moving the window.
                m_target->windowHandle()->startSystemResize(m_edges);
                event->accept();
                return;
            }
            QWidget::mousePressEvent(event);
        }

    private:
        QWidget* m_target = nullptr;
        Qt::Edges m_edges;
    };

    class FramelessResizeFilter : public QObject {
    public:
        explicit FramelessResizeFilter(QWidget* target)
            : QObject(target)
            , m_target(target)
        {
            target->setAttribute(Qt::WA_Hover, true);
        }

        void addEdge(ResizeEdgeWidget* edge)
        {
            m_edges.append(edge);
        }

        void layoutHandles()
        {
            if (m_target == nullptr) {
                return;
            }
            const bool usable = m_target->isVisible() && !m_target->isMaximized()
                && !m_target->isFullScreen() && !m_target->isMinimized();
            if (!usable) {
                for (const QPointer<ResizeEdgeWidget>& edge : m_edges) {
                    if (edge != nullptr) {
                        edge->hide();
                    }
                }
                return;
            }

            constexpr int margin = 5;
            const int w = m_target->width();
            const int h = m_target->height();
            for (const QPointer<ResizeEdgeWidget>& edgePtr : m_edges) {
                ResizeEdgeWidget* edge = edgePtr.data();
                if (edge == nullptr) {
                    continue;
                }
                const Qt::Edges flags = edge->edges();
                const bool left = flags.testFlag(Qt::LeftEdge);
                const bool right = flags.testFlag(Qt::RightEdge);
                const bool top = flags.testFlag(Qt::TopEdge);
                const bool bottom = flags.testFlag(Qt::BottomEdge);
                QRect rect;
                if (left && top) {
                    rect = QRect(0, 0, margin, margin);
                } else if (right && top) {
                    rect = QRect(w - margin, 0, margin, margin);
                } else if (left && bottom) {
                    rect = QRect(0, h - margin, margin, margin);
                } else if (right && bottom) {
                    rect = QRect(w - margin, h - margin, margin, margin);
                } else if (left) {
                    rect = QRect(0, 0, margin, h);
                } else if (right) {
                    rect = QRect(w - margin, 0, margin, h);
                } else if (top) {
                    rect = QRect(0, 0, w, margin);
                } else if (bottom) {
                    rect = QRect(0, h - margin, w, margin);
                }
                edge->setGeometry(rect);
                edge->show();
                edge->raise();
            }
        }

    protected:
        bool eventFilter(QObject* watched, QEvent* event) override
        {
            if (watched != m_target) {
                return false;
            }

            switch (event->type()) {
            case QEvent::Resize:
            case QEvent::Show:
            case QEvent::LayoutRequest:
            case QEvent::ChildAdded:
                layoutHandles();
                return false;
            case QEvent::Hide:
            case QEvent::Close:
                clearCursor();
                return false;
            case QEvent::WindowStateChange:
                if (m_target->isMaximized() || m_target->isFullScreen() || m_target->isMinimized()) {
                    clearCursor();
                }
                layoutHandles();
                return false;
            case QEvent::HoverLeave:
            case QEvent::Leave:
                clearCursor();
                return false;
            case QEvent::HoverMove:
            case QEvent::MouseMove:
            case QEvent::HoverEnter:
            case QEvent::Enter: {
                if (m_target->isMaximized() || m_target->isFullScreen()) {
                    clearCursor();
                    return false;
                }
                QPoint pos;
                if (event->type() == QEvent::HoverMove) {
                    pos = static_cast<QHoverEvent*>(event)->position().toPoint();
                } else if (event->type() == QEvent::MouseMove) {
                    pos = static_cast<QMouseEvent*>(event)->position().toPoint();
                } else {
                    pos = m_target->mapFromGlobal(QCursor::pos());
                }
                applyCursorForPosition(pos);
                return false;
            }
            case QEvent::MouseButtonPress: {
                if (m_target->isMaximized() || m_target->isFullScreen()) {
                    clearCursor();
                    return false;
                }
                const auto* mouse = static_cast<QMouseEvent*>(event);
                if (mouse->button() == Qt::LeftButton && m_target->windowHandle() != nullptr) {
                    const Qt::Edges edges = edgesAt(mouse->position().toPoint());
                    if (edges != Qt::Edges()) {
                        m_target->windowHandle()->startSystemResize(edges);
                        return true;
                    }
                }
                return false;
            }
            default:
                return false;
            }
        }

    private:
        Qt::Edges edgesAt(const QPoint& pos) const
        {
            constexpr int margin = 5;
            Qt::Edges edges;
            if (pos.x() <= margin) {
                edges |= Qt::LeftEdge;
            } else if (pos.x() >= m_target->width() - margin) {
                edges |= Qt::RightEdge;
            }
            if (pos.y() <= margin) {
                edges |= Qt::TopEdge;
            } else if (pos.y() >= m_target->height() - margin) {
                edges |= Qt::BottomEdge;
            }
            return edges;
        }

        void applyCursorForPosition(const QPoint& pos)
        {
            const Qt::Edges edges = edgesAt(pos);
            if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)) {
                setCursor(Qt::SizeFDiagCursor);
            } else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge)) {
                setCursor(Qt::SizeBDiagCursor);
            } else if (edges == Qt::LeftEdge || edges == Qt::RightEdge) {
                setCursor(Qt::SizeHorCursor);
            } else if (edges == Qt::TopEdge || edges == Qt::BottomEdge) {
                setCursor(Qt::SizeVerCursor);
            } else {
                clearCursor();
            }
        }

        void setCursor(Qt::CursorShape shape)
        {
            m_target->setCursor(shape);
            m_cursorSet = true;
        }

        void clearCursor()
        {
            if (m_cursorSet) {
                m_target->unsetCursor();
                m_cursorSet = false;
            }
        }

        QWidget* m_target = nullptr;
        QVector<QPointer<ResizeEdgeWidget>> m_edges;
        bool m_cursorSet = false;
    };

    auto* filter = new FramelessResizeFilter(window);
    window->installEventFilter(filter);

    const auto addEdge = [&](Qt::Edges edges, Qt::CursorShape cursorShape, const QString& name) {
        auto* edge = new ResizeEdgeWidget(window, edges, cursorShape);
        edge->setObjectName(name);
        edge->hide();
        filter->addEdge(edge);
    };
    addEdge(Qt::LeftEdge, Qt::SizeHorCursor, QStringLiteral("framelessResizeLeftEdge"));
    addEdge(Qt::RightEdge, Qt::SizeHorCursor, QStringLiteral("framelessResizeRightEdge"));
    addEdge(Qt::TopEdge, Qt::SizeVerCursor, QStringLiteral("framelessResizeTopEdge"));
    addEdge(Qt::BottomEdge, Qt::SizeVerCursor, QStringLiteral("framelessResizeBottomEdge"));
    addEdge(Qt::LeftEdge | Qt::TopEdge, Qt::SizeFDiagCursor, QStringLiteral("framelessResizeTopLeftCorner"));
    addEdge(Qt::RightEdge | Qt::TopEdge, Qt::SizeBDiagCursor, QStringLiteral("framelessResizeTopRightCorner"));
    addEdge(Qt::LeftEdge | Qt::BottomEdge, Qt::SizeBDiagCursor, QStringLiteral("framelessResizeBottomLeftCorner"));
    addEdge(Qt::RightEdge | Qt::BottomEdge, Qt::SizeFDiagCursor, QStringLiteral("framelessResizeBottomRightCorner"));
    filter->layoutHandles();
}

QMessageBox::StandardButton showPlainMessage(
    QWidget* parent, QMessageBox::Icon icon, const QString& title, const QString& text,
    QMessageBox::StandardButtons buttons, QMessageBox::StandardButton defaultButton)
{
    QMessageBox box(icon, title, text, buttons, parent);
    box.setTextFormat(Qt::PlainText);
    if (defaultButton != QMessageBox::NoButton) {
        box.setDefaultButton(defaultButton);
    }
    return static_cast<QMessageBox::StandardButton>(box.exec());
}

void paintIcon(QPainter& painter, const QRectF& rectangle, SettingsIconKind kind, const QColor& color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double unit = std::min(rectangle.width(), rectangle.height()) / 24.0;
    painter.translate(rectangle.center());
    painter.scale(unit, unit);
    painter.translate(-12.0, -12.0);

    QPen pen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (kind) {
    case SettingsIconKind::Gear:
        painter.drawEllipse(QPointF(12.0, 12.0), 3.4, 3.4);
        painter.drawEllipse(QPointF(12.0, 12.0), 7.2, 7.2);
        for (int index = 0; index < 8; ++index) {
            painter.save();
            painter.translate(12.0, 12.0);
            painter.rotate(index * 45.0);
            painter.drawLine(QPointF(0.0, -7.4), QPointF(0.0, -9.8));
            painter.restore();
        }
        break;
    case SettingsIconKind::Camera:
        painter.drawRoundedRect(QRectF(3.5, 6.8, 17.0, 12.2), 2.5, 2.5);
        painter.drawLine(QPointF(8.0, 6.8), QPointF(9.6, 4.5));
        painter.drawLine(QPointF(9.6, 4.5), QPointF(14.4, 4.5));
        painter.drawLine(QPointF(14.4, 4.5), QPointF(16.0, 6.8));
        painter.drawEllipse(QPointF(12.0, 12.9), 3.4, 3.4);
        break;
    case SettingsIconKind::Keyboard:
        painter.drawRoundedRect(QRectF(2.8, 6.0, 18.4, 12.0), 2.2, 2.2);
        painter.drawLine(QPointF(6.5, 10.0), QPointF(7.5, 10.0));
        painter.drawLine(QPointF(10.5, 10.0), QPointF(11.5, 10.0));
        painter.drawLine(QPointF(14.5, 10.0), QPointF(15.5, 10.0));
        painter.drawLine(QPointF(7.5, 14.2), QPointF(16.5, 14.2));
        break;
    case SettingsIconKind::Save: {
        QPainterPath path;
        path.moveTo(4.5, 4.5);
        path.lineTo(16.5, 4.5);
        path.lineTo(19.5, 7.5);
        path.lineTo(19.5, 19.5);
        path.lineTo(4.5, 19.5);
        path.closeSubpath();
        painter.drawPath(path);
        painter.drawRect(QRectF(8.0, 4.5, 7.0, 5.0));
        painter.drawRect(QRectF(7.5, 13.0, 9.0, 6.5));
        break;
    }
    case SettingsIconKind::Pen: {
        QPainterPath path;
        path.moveTo(4.2, 19.8);
        path.lineTo(8.5, 18.8);
        path.lineTo(19.0, 8.3);
        path.quadTo(20.4, 6.9, 19.0, 5.4);
        path.lineTo(18.6, 5.0);
        path.quadTo(17.1, 3.6, 15.7, 5.0);
        path.lineTo(5.2, 15.5);
        path.closeSubpath();
        painter.drawPath(path);
        painter.drawLine(QPointF(13.6, 7.0), QPointF(17.0, 10.4));
        break;
    }
    case SettingsIconKind::Info:
        painter.drawEllipse(QPointF(12.0, 12.0), 8.6, 8.6);
        painter.drawLine(QPointF(12.0, 11.2), QPointF(12.0, 16.5));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(12.0, 8.0), 1.15, 1.15);
        break;
    case SettingsIconKind::Folder: {
        QPainterPath path;
        path.moveTo(3.5, 7.0);
        path.lineTo(9.0, 7.0);
        path.lineTo(11.0, 9.2);
        path.lineTo(20.5, 9.2);
        path.lineTo(20.5, 18.0);
        path.lineTo(3.5, 18.0);
        path.closeSubpath();
        painter.drawPath(path);
        break;
    }
    case SettingsIconKind::Region: {
        QPen dashed = pen;
        dashed.setStyle(Qt::DashLine);
        dashed.setDashPattern({2.2, 2.0});
        painter.setPen(dashed);
        painter.drawRoundedRect(QRectF(4.2, 4.8, 15.6, 14.4), 1.8, 1.8);
        painter.setPen(pen);
        painter.drawLine(QPointF(12.0, 9.2), QPointF(12.0, 14.8));
        painter.drawLine(QPointF(9.2, 12.0), QPointF(14.8, 12.0));
        break;
    }
    case SettingsIconKind::Window:
        painter.drawRoundedRect(QRectF(3.5, 4.8, 17.0, 14.4), 2.2, 2.2);
        painter.drawLine(QPointF(3.5, 9.0), QPointF(20.5, 9.0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(6.5, 6.9), 0.9, 0.9);
        painter.drawEllipse(QPointF(9.3, 6.9), 0.9, 0.9);
        break;
    case SettingsIconKind::Monitor:
        painter.drawRoundedRect(QRectF(3.2, 4.5, 17.6, 12.0), 2.0, 2.0);
        painter.drawLine(QPointF(12.0, 16.5), QPointF(12.0, 19.6));
        painter.drawLine(QPointF(8.2, 19.6), QPointF(15.8, 19.6));
        break;
    case SettingsIconKind::FocusedScreen:
        painter.drawRoundedRect(QRectF(3.2, 4.5, 17.6, 12.0), 2.0, 2.0);
        painter.drawLine(QPointF(12.0, 16.5), QPointF(12.0, 19.6));
        painter.drawLine(QPointF(8.2, 19.6), QPointF(15.8, 19.6));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(12.0, 10.5), 2.3, 2.3);
        break;
    case SettingsIconKind::AllScreens:
        painter.drawRoundedRect(QRectF(2.5, 6.2, 11.8, 9.2), 1.6, 1.6);
        painter.drawRoundedRect(QRectF(10.6, 4.2, 11.0, 8.8), 1.6, 1.6);
        painter.drawLine(QPointF(8.4, 15.4), QPointF(8.4, 18.6));
        painter.drawLine(QPointF(5.5, 18.6), QPointF(11.3, 18.6));
        break;
    case SettingsIconKind::ChevronRight:
        painter.drawLine(QPointF(9.5, 6.2), QPointF(15.2, 12.0));
        painter.drawLine(QPointF(15.2, 12.0), QPointF(9.5, 17.8));
        break;
    case SettingsIconKind::Minimize:
        painter.drawLine(QPointF(5.0, 12.5), QPointF(19.0, 12.5));
        break;
    case SettingsIconKind::Maximize:
        painter.drawRoundedRect(QRectF(5.5, 5.5, 13.0, 13.0), 1.8, 1.8);
        break;
    case SettingsIconKind::Restore:
        painter.drawRoundedRect(QRectF(5.0, 8.5, 10.5, 10.5), 1.5, 1.5);
        painter.drawLine(QPointF(8.5, 5.0), QPointF(19.0, 5.0));
        painter.drawLine(QPointF(19.0, 5.0), QPointF(19.0, 15.5));
        break;
    case SettingsIconKind::Close:
        painter.drawLine(QPointF(6.0, 6.0), QPointF(18.0, 18.0));
        painter.drawLine(QPointF(18.0, 6.0), QPointF(6.0, 18.0));
        break;
    }

    painter.restore();
}

} // namespace SettingsTheme

ToggleSwitch::ToggleSwitch(QWidget* parent)
    : QCheckBox(parent)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    setCursor(Qt::PointingHandCursor);
    setFixedSize(kToggleWidth, kToggleHeight);
}

void ToggleSwitch::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    update();
}

QSize ToggleSwitch::sizeHint() const
{
    return QSize(kToggleWidth, kToggleHeight);
}

void ToggleSwitch::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QCheckBox::enterEvent(event);
}

void ToggleSwitch::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QCheckBox::leaveEvent(event);
}

void ToggleSwitch::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF track = QRectF(0.75, 0.75, kToggleWidth - 1.5, kToggleHeight - 1.5);
    const double radius = track.height() / 2.0;

    if (hasFocus()) {
        painter.setPen(QPen(QColor(m_colors.accent), 1.0, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.25, 0.25, -0.25, -0.25), radius + 1.0, radius + 1.0);
    }

    const bool enabled = isEnabled();
    if (isChecked()) {
        QColor fill(m_hovered && enabled ? m_colors.accentHover : m_colors.accent);
        if (!enabled) {
            fill.setAlpha(120);
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(track, radius, radius);
    } else {
        QColor stroke(m_hovered && enabled ? m_colors.textMuted : m_colors.borderStrong);
        if (!enabled) {
            stroke.setAlpha(110);
        }
        painter.setPen(QPen(stroke, 1.25));
        painter.setBrush(QColor(m_colors.surface));
        painter.drawRoundedRect(track, radius, radius);
    }

    const double knobSize = 14.0;
    const double knobY = (kToggleHeight - knobSize) / 2.0;
    const double knobX = isChecked() ? (kToggleWidth - knobSize - 3.0) : 3.0;
    QColor knob = isChecked()
        ? QColor(m_colors.accentText)
        : QColor(m_colors.isLight ? QStringLiteral("#525a69") : QStringLiteral("#9ca5b6"));
    if (!enabled) {
        knob.setAlpha(140);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(knob);
    painter.drawEllipse(QRectF(knobX, knobY, knobSize, knobSize));
}

ThemedCheckBox::ThemedCheckBox(const QString& text, QWidget* parent)
    : QCheckBox(text, parent)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    setCursor(Qt::PointingHandCursor);
    QFont boxFont = font();
    boxFont.setPixelSize(12);
    setFont(boxFont);
}

void ThemedCheckBox::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    update();
}

QSize ThemedCheckBox::sizeHint() const
{
    const QFontMetrics metrics(font());
    return QSize(22 + metrics.horizontalAdvance(text()) + 8, std::max(24, metrics.height() + 6));
}

void ThemedCheckBox::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QCheckBox::enterEvent(event);
}

void ThemedCheckBox::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QCheckBox::leaveEvent(event);
}

void ThemedCheckBox::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double boxSize = 15.0;
    const QRectF box(2.0, (height() - boxSize) / 2.0, boxSize, boxSize);
    if (hasFocus()) {
        painter.setPen(QPen(QColor(m_colors.accent), 1.0, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
    }

    if (isChecked()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(m_hovered ? m_colors.accentHover : m_colors.accent));
        painter.drawRoundedRect(box, 4.0, 4.0);

        QPen checkPen(QColor(m_colors.accentText), 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(checkPen);
        painter.drawLine(QPointF(box.left() + 3.4, box.center().y() + 0.2),
                         QPointF(box.left() + 6.2, box.bottom() - 3.6));
        painter.drawLine(QPointF(box.left() + 6.2, box.bottom() - 3.6),
                         QPointF(box.right() - 3.2, box.top() + 4.0));
    } else {
        painter.setPen(QPen(QColor(m_hovered ? m_colors.textMuted : m_colors.borderStrong), 1.2));
        painter.setBrush(QColor(m_colors.surface));
        painter.drawRoundedRect(box, 4.0, 4.0);
    }

    painter.setFont(font());
    painter.setPen(QColor(isEnabled() ? m_colors.textSecondary : m_colors.textMuted));
    painter.drawText(QRectF(23.0, 0.0, width() - 25.0, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
}

ThemeSegmentControl::ThemeSegmentControl(QWidget* parent)
    : QWidget(parent)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(3, 2, 3, 2);
    layout->setSpacing(2);

    const QVector<QPair<QString, QString>> options = {
        {QStringLiteral("dark"), I18n::text("settings.themeDark")},
        {QStringLiteral("light"), I18n::text("settings.themeLight")},
        {QStringLiteral("system"), I18n::text("settings.themeSystem")},
    };

    for (const auto& option : options) {
        auto* button = new RadioOptionButton(option.second, this);
        button->setObjectName(QStringLiteral("themeOption_%1").arg(option.first));
        connect(button, &QPushButton::clicked, this, [this, key = option.first]() {
            const bool changed = (m_theme != key);
            setCurrentTheme(key);
            if (changed) {
                emit themeChanged(key);
            }
        });
        m_buttons.append({option.first, button});
        layout->addWidget(button);
    }

    setFixedHeight(30);
    setCurrentTheme(m_theme);
    adjustSize();
}

QString ThemeSegmentControl::currentTheme() const
{
    return m_theme;
}

void ThemeSegmentControl::setCurrentTheme(const QString& theme)
{
    const QString normalized = theme.trimmed().toLower();
    m_theme = (normalized == QStringLiteral("light") || normalized == QStringLiteral("system"))
        ? normalized
        : QStringLiteral("dark");
    for (const auto& pair : m_buttons) {
        static_cast<RadioOptionButton*>(pair.second)->setSelected(pair.first == m_theme);
    }
    update();
}

void ThemeSegmentControl::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    for (const auto& pair : m_buttons) {
        static_cast<RadioOptionButton*>(pair.second)->setThemeColors(colors);
    }
    update();
}

void ThemeSegmentControl::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(m_colors.border), 1.0));
    painter.setBrush(QColor(m_colors.surface));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7.0, 7.0);
}

KeycapBadgeRow::KeycapBadgeRow(QWidget* parent)
    : QWidget(parent)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::NoFocus);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    rebuildChips();
}

void KeycapBadgeRow::setShortcut(const QString& shortcut)
{
    m_shortcut = shortcut.trimmed();
    rebuildChips();
}

void KeycapBadgeRow::setInteractive(bool interactive)
{
    m_interactive = interactive;
    setCursor(interactive ? Qt::PointingHandCursor : Qt::ArrowCursor);
    setFocusPolicy(interactive ? Qt::TabFocus : Qt::NoFocus);
}

void KeycapBadgeRow::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    rebuildChips();
}

void KeycapBadgeRow::mousePressEvent(QMouseEvent* event)
{
    if (m_interactive && event->button() == Qt::LeftButton) {
        m_pressedInside = true;
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void KeycapBadgeRow::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_interactive && event->button() == Qt::LeftButton) {
        const bool shouldEmit = m_pressedInside && rect().contains(event->position().toPoint());
        m_pressedInside = false;
        if (shouldEmit) {
            emit clicked();
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void KeycapBadgeRow::keyPressEvent(QKeyEvent* event)
{
    if (m_interactive && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
                          || event->key() == Qt::Key_Space)) {
        emit clicked();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void KeycapBadgeRow::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);
    if (m_interactive && hasFocus()) {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(QColor(m_colors.accent), 1.0, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
    }
}

void KeycapBadgeRow::rebuildChips()
{
    auto* horizontalLayout = qobject_cast<QHBoxLayout*>(layout());
    while (QLayoutItem* item = horizontalLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    QStringList parts;
    for (const QString& rawPart : m_shortcut.split(QLatin1Char('+'), Qt::SkipEmptyParts)) {
        const QString trimmed = rawPart.trimmed();
        if (!trimmed.isEmpty()) {
            parts.append(trimmed);
        }
    }
    if (parts.isEmpty()) {
        auto* emptyLabel = new QLabel(I18n::text("common.undefined"), this);
        emptyLabel->setTextFormat(Qt::PlainText);
        emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        emptyLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;")
                                      .arg(m_colors.textMuted));
        horizontalLayout->addWidget(emptyLabel);
        adjustSize();
        return;
    }

    for (int index = 0; index < parts.size(); ++index) {
        if (index > 0) {
            auto* plusLabel = new QLabel(QStringLiteral("+"), this);
            plusLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            plusLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;")
                                         .arg(m_colors.textMuted));
            horizontalLayout->addWidget(plusLabel);
        }
        auto* chip = new QLabel(displayToken(parts.at(index)), this);
        chip->setTextFormat(Qt::PlainText);
        chip->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        chip->setAlignment(Qt::AlignCenter);
        chip->setStyleSheet(QStringLiteral(
            "color: %1; background: %2; border: 1px solid %3; border-radius: 5px;"
            "padding: 2px 7px; font-size: 11.5px; font-weight: 500;")
                                .arg(m_colors.textPrimary, m_colors.surface, m_colors.borderStrong));
        horizontalLayout->addWidget(chip);
    }
    adjustSize();
}

SidebarNavButton::SidebarNavButton(SettingsIconKind iconKind, const QString& label, QWidget* parent)
    : QPushButton(label, parent)
    , m_iconKind(iconKind)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setFlat(true);
    setFixedHeight(34);
    QFont font = this->font();
    font.setPixelSize(13);
    setFont(font);
}

void SidebarNavButton::setActive(bool active)
{
    m_active = active;
    setCheckable(true);
    setChecked(active);
    update();
}

void SidebarNavButton::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    update();
}

QSize SidebarNavButton::sizeHint() const
{
    return QSize(176, 34);
}

void SidebarNavButton::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QPushButton::enterEvent(event);
}

void SidebarNavButton::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QPushButton::leaveEvent(event);
}

void SidebarNavButton::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bounds = QRectF(rect()).adjusted(0.0, 1.0, 0.0, -1.0);
    if (m_active) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(m_colors.navActiveBackground));
        painter.drawRoundedRect(bounds, 7.0, 7.0);

        painter.setBrush(QColor(m_colors.indicatorBar));
        painter.drawRoundedRect(QRectF(2.5, (height() - 16.0) / 2.0, 3.0, 16.0), 1.5, 1.5);
    } else if (m_hovered) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_colors.isLight ? QColor(0, 0, 0, 9) : QColor(255, 255, 255, 12));
        painter.drawRoundedRect(bounds, 7.0, 7.0);
    }
    if (hasFocus()) {
        painter.setPen(QPen(QColor(m_colors.accent), 1.0, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5), 7.0, 7.0);
    }

    const QColor foreground = m_active ? QColor(m_colors.textPrimary) : QColor(m_colors.textSecondary);
    SettingsTheme::paintIcon(painter, QRectF(14.0, (height() - 16.0) / 2.0, 16.0, 16.0), m_iconKind, foreground);

    QFont drawFont = font();
    drawFont.setWeight(m_active ? QFont::DemiBold : QFont::Normal);
    painter.setFont(drawFont);
    painter.setPen(foreground);
    painter.drawText(QRectF(39.0, 0.0, width() - 46.0, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
}

SettingsTitleBar::SettingsTitleBar(const QString& title, QWidget* parent)
    : QWidget(parent)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    setFixedHeight(kTitleBarHeight);
    setObjectName(QStringLiteral("settingsTitleBar"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 0, 8, 0);
    layout->setSpacing(10);

    m_appIconWidget = new AppIconWidget(this);
    layout->addWidget(m_appIconWidget);

    m_titleLabel = new QLabel(title, this);
    m_titleLabel->setTextFormat(Qt::PlainText);
    QFont titleFont = m_titleLabel->font();
    titleFont.setPixelSize(13);
    titleFont.setWeight(QFont::DemiBold);
    m_titleLabel->setFont(titleFont);
    layout->addWidget(m_titleLabel);
    layout->addStretch(1);

    auto* minimizeButton = new WindowChromeButton(SettingsIconKind::Minimize, false, this);
    minimizeButton->setToolTip(I18n::text("common.minimize"));
    connect(minimizeButton, &QPushButton::clicked, this, &SettingsTitleBar::minimizeRequested);
    m_minimizeButton = minimizeButton;
    layout->addWidget(minimizeButton);

    auto* maximizeButton = new WindowChromeButton(SettingsIconKind::Maximize, false, this);
    maximizeButton->setToolTip(I18n::text("common.maximize"));
    connect(maximizeButton, &QPushButton::clicked, this, &SettingsTitleBar::maximizeToggleRequested);
    m_maximizeButton = maximizeButton;
    layout->addWidget(maximizeButton);

    auto* closeButton = new WindowChromeButton(SettingsIconKind::Close, true, this);
    closeButton->setToolTip(I18n::text("common.close"));
    connect(closeButton, &QPushButton::clicked, this, &SettingsTitleBar::closeRequested);
    m_closeButton = closeButton;
    layout->addWidget(closeButton);

    setThemeColors(m_colors);
}

void SettingsTitleBar::setTitle(const QString& title)
{
    m_titleLabel->setText(title);
}

SettingsComboBox::SettingsComboBox(QWidget* parent)
    : QComboBox(parent)
    , m_colors(SettingsTheme::colorsForTheme(false))
{
    setCursor(Qt::PointingHandCursor);
}

void SettingsComboBox::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    update();
}

void SettingsComboBox::paintEvent(QPaintEvent* event)
{
    QComboBox::paintEvent(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QColor chevronColor(isEnabled() ? m_colors.textSecondary : m_colors.textMuted);
    if (!isEnabled()) {
        chevronColor.setAlpha(120);
    }
    painter.setPen(QPen(chevronColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const double centerX = width() - 13.0;
    const double centerY = height() / 2.0 + 0.5;
    painter.drawLine(QPointF(centerX - 3.6, centerY - 1.8), QPointF(centerX, centerY + 1.8));
    painter.drawLine(QPointF(centerX, centerY + 1.8), QPointF(centerX + 3.6, centerY - 1.8));
}

void SettingsTitleBar::setThemeColors(const SettingsThemeColors& colors)
{
    m_colors = colors;
    m_titleLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(colors.textPrimary));
    if (m_appIconWidget != nullptr) {
        static_cast<AppIconWidget*>(m_appIconWidget)->setColor(QColor(colors.textPrimary));
    }
    static_cast<WindowChromeButton*>(m_minimizeButton)->setThemeColors(colors);
    static_cast<WindowChromeButton*>(m_maximizeButton)->setThemeColors(colors);
    static_cast<WindowChromeButton*>(m_closeButton)->setThemeColors(colors);
    update();
}

void SettingsTitleBar::setMaximizedState(bool maximized)
{
    static_cast<WindowChromeButton*>(m_maximizeButton)->setIconKind(
        maximized ? SettingsIconKind::Restore : SettingsIconKind::Maximize);
}

void SettingsTitleBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window() != nullptr && window()->windowHandle() != nullptr) {
        if (!window()->isMaximized() && !window()->isFullScreen()) {
            const int margin = 5;
            const QPoint pos = event->position().toPoint();
            Qt::Edges edges;
            if (pos.y() <= margin) {
                edges |= Qt::TopEdge;
            }
            if (pos.x() <= margin) {
                edges |= Qt::LeftEdge;
            } else if (pos.x() >= width() - margin) {
                edges |= Qt::RightEdge;
            }
            if (edges != Qt::Edges()) {
                // On an edge, try resizing and consume the press even if the
                // compositor refuses it; never fall back to moving the window.
                window()->windowHandle()->startSystemResize(edges);
                event->accept();
                return;
            }
        }
        if (window()->windowHandle()->startSystemMove()) {
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void SettingsTitleBar::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        emit maximizeToggleRequested();
    }
    QWidget::mouseDoubleClickEvent(event);
}

void SettingsTitleBar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(m_colors.titleBarBackground));
    painter.setPen(QPen(QColor(m_colors.border), 1.0));
    painter.drawLine(QPointF(0.0, height() - 0.5), QPointF(width(), height() - 0.5));
}
