#include "gui/ControlWindow.h"
#include "core/I18n.h"
#include "gui/SettingsPanel.h"

#include "core/FileNaming.h"

#include <QCloseEvent>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QFontMetrics>
#include <QPainter>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr int kSidebarWidth = 196;
constexpr int kRowMinHeight = 31;

class SmallVectorIcon : public QWidget {
public:
    SmallVectorIcon(SettingsIconKind kind, int boxSize, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_kind(kind)
    {
        setFixedSize(boxSize, boxSize);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void setColor(const QColor& color)
    {
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        SettingsTheme::paintIcon(painter, QRectF(rect()).adjusted(2, 2, -2, -2), m_kind, m_color);
    }

private:
    SettingsIconKind m_kind;
    QColor m_color { QStringLiteral("#c8ceda") };
};

class CaptureModeRowButton : public QPushButton {
public:
    CaptureModeRowButton(SettingsIconKind iconKind, const QString& title, const QString& description,
                         const QString& emptyShortcutLabel, QWidget* parent = nullptr)
        : QPushButton(parent)
        , m_title(title)
        , m_description(description)
        , m_emptyShortcutLabel(emptyShortcutLabel)
        , m_colors(SettingsTheme::colorsForTheme(false))
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setFlat(true);
        setMinimumHeight(48);
        setAccessibleName(title);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(14, 6, 12, 6);
        layout->setSpacing(12);

        m_iconWidget = new SmallVectorIcon(iconKind, 22, this);
        layout->addWidget(m_iconWidget);

        auto* textColumn = new QVBoxLayout();
        textColumn->setContentsMargins(0, 0, 0, 0);
        textColumn->setSpacing(2);
        m_titleLabel = new QLabel(title, this);
        m_titleLabel->setTextFormat(Qt::PlainText);
        m_titleLabel->setWordWrap(true);
        m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_descriptionLabel = new QLabel(description, this);
        m_descriptionLabel->setTextFormat(Qt::PlainText);
        m_descriptionLabel->setWordWrap(true);
        m_descriptionLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        textColumn->addWidget(m_titleLabel);
        textColumn->addWidget(m_descriptionLabel);
        layout->addLayout(textColumn, 1);

        m_badge = new KeycapBadgeRow(this);
        m_badge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(m_badge, 0, Qt::AlignRight | Qt::AlignVCenter);

        m_emptyLabel = new QLabel(emptyShortcutLabel, this);
        m_emptyLabel->setTextFormat(Qt::PlainText);
        m_emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(m_emptyLabel, 0, Qt::AlignRight | Qt::AlignVCenter);

        m_chevronWidget = new SmallVectorIcon(SettingsIconKind::ChevronRight, 16, this);
        layout->addWidget(m_chevronWidget);

        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setShortcutText(QString());
        setThemeColors(m_colors);
        updateRowHeight();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QPushButton::resizeEvent(event);
        updateRowHeight();
    }

public:
    void setShortcutText(const QString& shortcut)
    {
        const QString trimmed = shortcut.trimmed();
        const bool hasShortcut = !trimmed.isEmpty();
        m_badge->setShortcut(trimmed);
        m_badge->setVisible(hasShortcut);
        m_emptyLabel->setVisible(!hasShortcut && !m_emptyShortcutLabel.isEmpty());
        const QString tooltip = hasShortcut
            ? QStringLiteral("%1 (%2) — %3").arg(m_title, trimmed, m_description)
            : QStringLiteral("%1 — %2").arg(m_title, m_description);
        setToolTip(QStringLiteral("<qt>%1</qt>").arg(tooltip.toHtmlEscaped()));
        updateRowHeight();
        updateGeometry();
    }

    QSize sizeHint() const override
    {
        const int w = width() > 0 ? width() : 360;
        return QSize(std::max(320, QPushButton::sizeHint().width()), requiredHeightForWidth(w));
    }

    QSize minimumSizeHint() const override
    {
        return QSize(260, 48);
    }

    bool hasHeightForWidth() const override
    {
        return true;
    }

    int heightForWidth(int w) const override
    {
        return requiredHeightForWidth(w);
    }

    void setThemeColors(const SettingsThemeColors& colors)
    {
        m_colors = colors;
        m_iconWidget->setColor(QColor(colors.accent));
        m_titleLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 13px; font-weight: 600; background: transparent;")
                .arg(colors.textPrimary));
        m_descriptionLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 11.5px; background: transparent;")
                .arg(colors.textMuted));
        m_emptyLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 11.5px; background: transparent;")
                .arg(colors.textMuted));
        m_badge->setThemeColors(colors);
        m_chevronWidget->setColor(QColor(colors.textMuted));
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

        const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QColor fill(m_hovered ? m_colors.surfaceHover : m_colors.surface);
        if (isDown()) {
            fill = QColor(m_colors.navActiveBackground);
        }
        const QColor borderColor = hasFocus()
            ? QColor(m_colors.accent)
            : (m_hovered ? QColor(m_colors.borderStrong) : QColor(m_colors.border));
        painter.setPen(QPen(borderColor, hasFocus() ? 1.4 : 1.0));
        painter.setBrush(fill);
        painter.drawRoundedRect(bounds, 8.0, 8.0);
    }

private:
    int requiredHeightForWidth(int rowWidth) const
    {
        if (rowWidth <= 0) {
            return 48;
        }
        int visibleItems = 3; // icon, text column, chevron
        int trailingWidth = 0;
        if (m_badge != nullptr && !m_badge->isHidden()) {
            trailingWidth = m_badge->sizeHint().width();
            ++visibleItems;
        } else if (m_emptyLabel != nullptr && !m_emptyLabel->isHidden() && !m_emptyLabel->text().isEmpty()) {
            trailingWidth = m_emptyLabel->sizeHint().width();
            ++visibleItems;
        }
        const QMargins margins = layout() != nullptr ? layout()->contentsMargins() : QMargins(14, 6, 12, 6);
        const int spacing = (layout() != nullptr && layout()->spacing() >= 0) ? layout()->spacing() : 12;
        const int iconWidth = m_iconWidget != nullptr ? m_iconWidget->width() : 22;
        const int chevronWidth = m_chevronWidget != nullptr ? m_chevronWidget->width() : 16;
        const int textWidth = std::max(40, rowWidth - margins.left() - margins.right()
                                             - iconWidth - chevronWidth - trailingWidth
                                             - spacing * (visibleItems - 1) - 2);
        const auto labelHeight = [textWidth](const QLabel* label) {
            const int wrapped = label != nullptr ? label->heightForWidth(textWidth) : -1;
            return wrapped > 0 ? wrapped : (label != nullptr ? label->fontMetrics().height() : 16);
        };
        const int contentHeight = labelHeight(m_titleLabel) + 2 + labelHeight(m_descriptionLabel);
        return std::max(48, margins.top() + margins.bottom() + contentHeight);
    }

    void updateRowHeight()
    {
        const int required = requiredHeightForWidth(width() > 0 ? width() : 360);
        if (minimumHeight() != required) {
            setMinimumHeight(required);
        }
    }

    QString m_title;
    QString m_description;
    QString m_emptyShortcutLabel;
    SettingsThemeColors m_colors;
    bool m_hovered = false;
    SmallVectorIcon* m_iconWidget = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_descriptionLabel = nullptr;
    KeycapBadgeRow* m_badge = nullptr;
    QLabel* m_emptyLabel = nullptr;
    SmallVectorIcon* m_chevronWidget = nullptr;
};

QString pageTitleForControl(ControlWindow::Page page)
{
    switch (page) {
    case ControlWindow::Page::Capture: return I18n::text("nav.capture");
    case ControlWindow::Page::General: return I18n::text("nav.general");
    case ControlWindow::Page::CaptureSettings: return I18n::text("nav.captureOptions");
    case ControlWindow::Page::Storage: return I18n::text("nav.saveExport");
    case ControlWindow::Page::Shortcuts: return I18n::text("nav.shortcuts");
    case ControlWindow::Page::Annotations: return I18n::text("nav.annotations");
    case ControlWindow::Page::About: return I18n::text("nav.about");
    }
    return I18n::text("nav.capture");
}

QString formatSummaryText(const ApplicationSettings& settings)
{
    const QString formatName = settings.imageFormat.toUpper();
    const QString qualityPart = (settings.imageFormat == QStringLiteral("png"))
        ? formatName
        : QStringLiteral("%1 (%2%)").arg(formatName).arg(settings.imageQuality);
    const QString delayPart = (settings.captureDelaySeconds > 0)
        ? I18n::text("capture.delaySeconds").arg(settings.captureDelaySeconds)
        : I18n::text("capture.noDelay");
    return QStringLiteral("%1 · %2").arg(qualityPart, delayPart);
}

QString behaviorSummaryText(const ApplicationSettings& settings)
{
    QStringList parts;
    parts.append(settings.openEditorAfterCapture
                     ? I18n::text("capture.annotationsActive")
                     : I18n::text("capture.saveDirect"));
    if (settings.copyAfterCapture) {
        parts.append(I18n::text("capture.autoCopy"));
    }
    if (settings.includeCursor) {
        parts.append(I18n::text("capture.withCursor"));
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace

ControlWindow::ControlWindow(const ApplicationSettings& settings, const QString& statusMessage,
                             const SettingsRepository& repository, QWidget* parent)
    : QWidget(parent)
    , m_repository(repository)
    , m_settings(settings)
    , m_colors(SettingsTheme::colorsForTheme(SettingsTheme::resolveIsLight(settings.theme)))
{
    m_settings.validate();
    setObjectName(QStringLiteral("controlWindow"));
    setWindowTitle(I18n::text("app.windowTitle"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/screenqueen.svg")));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    SettingsTheme::installFramelessResizeSupport(this);
    setMinimumSize(780, 560);
    resize(920, 720);
    m_lastStatusMessage = statusMessage;
    createInterface(statusMessage);
    refreshContent();
    applyTheme(m_settings.theme);
}


void ControlWindow::rebuildInterfaceForLanguage()
{
    m_settings.language = I18n::currentLanguage();
    const Page targetPage = m_currentPageIndex;
    const Page enumCapture = Page::Capture;

    // Localiza o body antigo (segundo item do rootLayout do m_chromeRoot: 0 = titleBar, 1 = body)
    QWidget* oldBody = nullptr;
    if (m_chromeRoot != nullptr && m_chromeRoot->layout() != nullptr
        && m_chromeRoot->layout()->itemAt(1) != nullptr) {
        oldBody = m_chromeRoot->layout()->itemAt(1)->widget();
    }
    if (oldBody != nullptr) {
        oldBody->hide();
        oldBody->setObjectName(QStringLiteral("retiredBody"));
        // Remove do layout via takeAt antes de desanexar (sem deletar QLayout manualmente)
        m_chromeRoot->layout()->removeWidget(oldBody);
        oldBody->setParent(nullptr);
        oldBody->deleteLater();
    }

    m_navButtons.clear();
    m_modeButtons.clear();
    m_stack = nullptr;
    m_settingsPanel = nullptr;
    m_settingsActionButtons = nullptr;
    m_statusBanner = nullptr;
    m_statusLabel = nullptr;
    m_folderPathEdit = nullptr;
    m_formatSummaryLabel = nullptr;
    m_behaviorSummaryLabel = nullptr;

    // Reutiliza m_chromeRoot e m_titleBar existentes, recriando somente o conteúdo interno (body)
    if (m_titleBar != nullptr) {
        m_titleBar->setTitle(I18n::text("app.windowTitle"));
    }
    createInterfaceBody(m_lastStatusMessage);
    refreshContent();
    applyTheme(m_settings.theme);
    (void)enumCapture;
    navigateToPage(targetPage);
}

QWidget* ControlWindow::makeSectionHeading(const QString& text, QWidget* parent)
{
    auto* heading = new QLabel(text, parent);
    heading->setObjectName(QStringLiteral("sectionHeading"));
    heading->setContentsMargins(0, 10, 0, 2);
    return heading;
}

QWidget* ControlWindow::makeInfoRow(const QString& labelText, QWidget* control, QWidget* parent,
                                     bool expandControl, QWidget* buddy)
{
    auto* row = new QWidget(parent);
    row->setMinimumHeight(kRowMinHeight);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(16);

    auto* label = new QLabel(labelText, row);
    label->setObjectName(QStringLiteral("rowLabel"));
    QWidget* focusTarget = buddy != nullptr ? buddy : control;
    label->setBuddy(focusTarget);
    if (focusTarget->accessibleName().isEmpty()) {
        focusTarget->setAccessibleName(labelText);
    }
    if (control != focusTarget && control->accessibleName().isEmpty()) {
        control->setAccessibleName(labelText);
    }
    if (expandControl) {
        layout->addWidget(label, 0);
        layout->addWidget(control, 1, Qt::AlignVCenter);
    } else {
        layout->addWidget(label, 1);
        layout->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
    }
    return row;
}

void ControlWindow::createInterface(const QString& statusMessage)
{
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    m_chromeRoot = new QWidget(this);
    m_chromeRoot->setObjectName(QStringLiteral("settingsChromeRoot"));
    m_chromeRoot->setAttribute(Qt::WA_StyledBackground, true);
    outerLayout->addWidget(m_chromeRoot);

    auto* rootLayout = new QVBoxLayout(m_chromeRoot);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_titleBar = new SettingsTitleBar(I18n::text("app.windowTitle"), m_chromeRoot);
    connect(m_titleBar, &SettingsTitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &SettingsTitleBar::maximizeToggleRequested, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    connect(m_titleBar, &SettingsTitleBar::closeRequested, this, &QWidget::close);
    rootLayout->addWidget(m_titleBar);

    createInterfaceBody(statusMessage);
    navigateToPage(Page::Capture);
}

void ControlWindow::createInterfaceBody(const QString& statusMessage)
{
    auto* rootLayout = qobject_cast<QVBoxLayout*>(m_chromeRoot->layout());
    auto* body = new QWidget(m_chromeRoot);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    auto* sidebar = new QWidget(body);
    sidebar->setObjectName(QStringLiteral("settingsSidebar"));
    sidebar->setAttribute(Qt::WA_StyledBackground, true);
    sidebar->setFixedWidth(kSidebarWidth);
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(10, 12, 10, 12);
    sidebarLayout->setSpacing(3);

    const struct NavEntry {
        Page page;
        SettingsIconKind icon;
        QString label;
    } navEntries[] = {
        {Page::Capture, SettingsIconKind::Camera, I18n::text("nav.capture")},
        {Page::General, SettingsIconKind::Gear, I18n::text("nav.general")},
        {Page::CaptureSettings, SettingsIconKind::FocusedScreen, I18n::text("nav.captureOptions")},
        {Page::Storage, SettingsIconKind::Save, I18n::text("nav.saveExport")},
        {Page::Shortcuts, SettingsIconKind::Keyboard, I18n::text("nav.shortcuts")},
        {Page::Annotations, SettingsIconKind::Pen, I18n::text("nav.annotations")},
        {Page::About, SettingsIconKind::Info, I18n::text("nav.about")},
    };

    for (const NavEntry& entry : navEntries) {
        auto* button = new SidebarNavButton(entry.icon, entry.label, sidebar);
        button->setObjectName(QStringLiteral("controlNavButton_%1").arg(static_cast<int>(entry.page)));
        connect(button, &QPushButton::clicked, this, [this, page = entry.page]() { navigateToPage(page); });
        m_navButtons.append({entry.page, button});
        sidebarLayout->addWidget(button);
    }
    sidebarLayout->addStretch(1);
    bodyLayout->addWidget(sidebar);

    auto* contentPane = new QWidget(body);
    contentPane->setObjectName(QStringLiteral("settingsContentPane"));
    contentPane->setAttribute(Qt::WA_StyledBackground, true);
    auto* contentLayout = new QVBoxLayout(contentPane);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    auto* headerWrapper = new QWidget(contentPane);
    auto* headerLayout = new QVBoxLayout(headerWrapper);
    headerLayout->setContentsMargins(28, 14, 28, 0);
    headerLayout->setSpacing(10);
    m_pageTitleLabel = new QLabel(I18n::text("nav.capture"), headerWrapper);
    m_pageTitleLabel->setObjectName(QStringLiteral("pageTitleLabel"));
    headerLayout->addWidget(m_pageTitleLabel);
    auto* headerDivider = new QFrame(headerWrapper);
    headerDivider->setObjectName(QStringLiteral("headerDivider"));
    headerDivider->setFrameShape(QFrame::HLine);
    headerLayout->addWidget(headerDivider);
    contentLayout->addWidget(headerWrapper);

    m_settingsPanel = new SettingsPanel(m_repository, m_settings, this, this);
    m_stack = new QStackedWidget(contentPane);
    m_stack->addWidget(createCapturePage(statusMessage));            // Page::Capture = 0
    m_stack->addWidget(m_settingsPanel->generalPage());              // Page::General = 1
    m_stack->addWidget(m_settingsPanel->capturePage());              // Page::CaptureSettings = 2
    m_stack->addWidget(m_settingsPanel->storagePage());              // Page::Storage = 3
    m_stack->addWidget(m_settingsPanel->shortcutsPage());            // Page::Shortcuts = 4
    m_stack->addWidget(m_settingsPanel->annotationsPage());          // Page::Annotations = 5
    m_stack->addWidget(createAboutPage());                           // Page::About = 6
    contentLayout->addWidget(m_stack, 1);

    connect(m_settingsPanel, &SettingsPanel::settingsApplied, this, [this](const ApplicationSettings& applied) {
        m_settings = applied;
        m_settings.validate();
        refreshContent();
        emit settingsApplied(m_settings);
    });
    connect(m_settingsPanel, &SettingsPanel::themePreviewChanged, this, &ControlWindow::applyTheme);
    connect(m_settingsPanel, &SettingsPanel::languageChanged, this, [this](const QString& language) {
        // Adia reconstrução para depois do retorno do sinal: evita destruir o widget que emitiu o evento
        m_settings.language = language;
        QTimer::singleShot(0, this, [this, language]() {
            m_settings.language = language;
            rebuildInterfaceForLanguage();
        });
    });

    connect(m_settingsPanel, &SettingsPanel::statusMessageChanged, this, [this](const QString& message) {
        m_footerStatusLabel->setText(message);
    });
    connect(m_settingsPanel, &SettingsPanel::requestCloseSettings, this, [this]() {
        });

    auto* footer = new QWidget(contentPane);
    footer->setObjectName(QStringLiteral("settingsFooter"));
    footer->setAttribute(Qt::WA_StyledBackground, true);
    footer->setMinimumHeight(54);
    footer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(24, 8, 24, 8);
    footerLayout->setSpacing(10);

    auto* footerLabel = new QLabel(I18n::text("capture.readyStatus"), footer);
    footerLabel->setObjectName(QStringLiteral("footerStatusLabel"));
    footerLabel->setWordWrap(true);
    footerLabel->setMinimumWidth(0);
    footerLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_footerStatusLabel = footerLabel;
    footerLayout->addWidget(m_footerStatusLabel, 1);

    m_settingsActionButtons = new QDialogButtonBox(
        QDialogButtonBox::RestoreDefaults | QDialogButtonBox::Save | QDialogButtonBox::Apply, footer);
    auto* resetButton = m_settingsActionButtons->button(QDialogButtonBox::RestoreDefaults);
    resetButton->setText(I18n::text("common.reset"));
    resetButton->setIcon(QIcon());
    resetButton->setObjectName(QStringLiteral("ghostFooterButton"));
    resetButton->setCursor(Qt::PointingHandCursor);

    QPushButton* saveButton = m_settingsActionButtons->button(QDialogButtonBox::Save);
    saveButton->setText(I18n::text("common.save"));
    saveButton->setIcon(QIcon());
    saveButton->setObjectName(QStringLiteral("primaryFooterButton"));
    saveButton->setCursor(Qt::PointingHandCursor);

    QPushButton* applyButton = m_settingsActionButtons->button(QDialogButtonBox::Apply);
    applyButton->setText(I18n::text("common.apply"));
    applyButton->setIcon(QIcon());
    applyButton->setObjectName(QStringLiteral("primaryFooterButton"));
    applyButton->setCursor(Qt::PointingHandCursor);

    connect(resetButton, &QPushButton::clicked, m_settingsPanel, &SettingsPanel::resetToDefaults);
    connect(saveButton, &QPushButton::clicked, m_settingsPanel, &SettingsPanel::saveSettings);
    connect(applyButton, &QPushButton::clicked, m_settingsPanel, &SettingsPanel::applySettings);
    footerLayout->addWidget(m_settingsActionButtons, 0, Qt::AlignRight | Qt::AlignVCenter);

    m_quickCaptureButton = new QPushButton(I18n::text("capture.newCapture"), footer);
    m_quickCaptureButton->setObjectName(QStringLiteral("quickCaptureButton"));
    m_quickCaptureButton->setProperty("buttonRole", QStringLiteral("primary"));
    m_quickCaptureButton->setCursor(Qt::PointingHandCursor);
    connect(m_quickCaptureButton, &QPushButton::clicked, this, [this]() {
        emit captureRequested(CaptureMode::Region);
    });
    footerLayout->addWidget(m_quickCaptureButton);

    contentLayout->addWidget(footer);

    bodyLayout->addWidget(contentPane, 1);
    rootLayout->addWidget(body, 1);

}


QWidget* ControlWindow::createCapturePage(const QString& statusMessage)
{
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("controlCaptureScrollArea"));
    scroll->setProperty("settingsScroll", true);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("settingsScrollContent"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(28, 8, 28, 18);
    layout->setSpacing(5);

    m_statusBanner = new QWidget(content);
    m_statusBanner->setObjectName(QStringLiteral("statusBanner"));
    m_statusBanner->setAttribute(Qt::WA_StyledBackground, true);
    auto* bannerLayout = new QHBoxLayout(m_statusBanner);
    bannerLayout->setContentsMargins(14, 10, 14, 10);
    m_statusLabel = new QLabel(statusMessage.trimmed(), m_statusBanner);
    m_statusLabel->setObjectName(QStringLiteral("statusBannerLabel"));
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setWordWrap(true);
    bannerLayout->addWidget(m_statusLabel);
    m_statusBanner->setVisible(!statusMessage.trimmed().isEmpty());
    layout->addWidget(m_statusBanner);

    layout->addWidget(makeSectionHeading(I18n::text("capture.modesHeading"), content));

    auto addModeRow = [this, content, layout](const QString& objectName, SettingsIconKind icon,
                                              const QString& title, const QString& description,
                                              const QString& emptyShortcutLabel, CaptureMode mode) {
        auto* button = new CaptureModeRowButton(icon, title, description, emptyShortcutLabel, content);
        button->setObjectName(objectName);
        connect(button, &QPushButton::clicked, this, [this, mode]() { emit captureRequested(mode); });
        m_modeButtons.append(button);
        layout->addWidget(button);
        return button;
    };

    m_regionButton = addModeRow(
        QStringLiteral("captureRegionButton"), SettingsIconKind::Region,
        I18n::text("capture.region"), I18n::text("capture.regionDesc"),
        QString(), CaptureMode::Region);
    m_windowButton = addModeRow(
        QStringLiteral("captureWindowButton"), SettingsIconKind::Window,
        I18n::text("capture.window"), I18n::text("capture.windowDesc"),
        QString(), CaptureMode::Window);
    m_monitorButton = addModeRow(
        QStringLiteral("captureMonitorButton"), SettingsIconKind::Monitor,
        I18n::text("capture.monitor"), I18n::text("capture.monitorDesc"),
        QString(), CaptureMode::Monitor);
    m_screenButton = addModeRow(
        QStringLiteral("captureScreenButton"), SettingsIconKind::FocusedScreen,
        I18n::text("capture.focusedScreen"), I18n::text("capture.focusedScreenDesc"),
        I18n::text("common.direct"), CaptureMode::Screen);
    m_fullButton = addModeRow(
        QStringLiteral("captureFullButton"), SettingsIconKind::AllScreens,
        I18n::text("capture.allScreens"), I18n::text("capture.allScreensDesc"),
        QString(), CaptureMode::Full);
    m_scrollingButton = addModeRow(
        QStringLiteral("captureScrollingButton"), SettingsIconKind::Monitor,
        I18n::text("capture.scrollingMode"), I18n::text("capture.scrollingDesc"),
        QStringLiteral("Scroll"), CaptureMode::Scrolling);
    m_freezeButton = addModeRow(
        QStringLiteral("captureFreezeButton"), SettingsIconKind::Camera,
        I18n::text("capture.freezeMode"), I18n::text("capture.freezeDesc"),
        m_settings.freezeShortcut, CaptureMode::Freeze);

    layout->addSpacing(4);
    layout->addWidget(makeSectionHeading(I18n::text("capture.sessionSummary"), content));

    auto* folderPill = new QWidget(content);
    folderPill->setObjectName(QStringLiteral("sessionFolderPill"));
    folderPill->setAttribute(Qt::WA_StyledBackground, true);
    folderPill->setMinimumWidth(0);
    folderPill->setMaximumWidth(440);
    folderPill->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* folderLayout = new QHBoxLayout(folderPill);
    folderLayout->setContentsMargins(6, 0, 0, 0);
    folderLayout->setSpacing(4);
    auto* folderIcon = new SmallVectorIcon(SettingsIconKind::Folder, 24, folderPill);
    folderIcon->setObjectName(QStringLiteral("controlFolderIcon"));
    m_folderPathEdit = new QLineEdit(folderPill);
    m_folderPathEdit->setObjectName(QStringLiteral("saveDirectoryEdit"));
    m_folderPathEdit->setMinimumWidth(0);
    m_folderPathEdit->setReadOnly(true);
    m_folderPathEdit->setAccessibleName(I18n::text("capture.defaultFolder"));
    auto* openFolderButton = new QPushButton(I18n::text("common.open"), folderPill);
    openFolderButton->setObjectName(QStringLiteral("sessionOpenFolderButton"));
    openFolderButton->setProperty("buttonRole", QStringLiteral("secondary"));
    openFolderButton->setAccessibleName(I18n::text("common.openDefaultFolder"));
    openFolderButton->setCursor(Qt::PointingHandCursor);
    folderLayout->addWidget(folderIcon);
    folderLayout->addWidget(m_folderPathEdit, 1);
    folderLayout->addWidget(openFolderButton);
    connect(openFolderButton, &QPushButton::clicked, this, &ControlWindow::openCapturesFolder);
    layout->addWidget(makeInfoRow(I18n::text("capture.defaultFolder"), folderPill, content, true, m_folderPathEdit));

    m_formatSummaryLabel = new QLabel(content);
    m_formatSummaryLabel->setObjectName(QStringLiteral("sessionValueLabel"));
    m_formatSummaryLabel->setTextFormat(Qt::PlainText);
    layout->addWidget(makeInfoRow(I18n::text("capture.formatAndDelay"), m_formatSummaryLabel, content));

    m_behaviorSummaryLabel = new QLabel(content);
    m_behaviorSummaryLabel->setObjectName(QStringLiteral("sessionValueLabel"));
    m_behaviorSummaryLabel->setTextFormat(Qt::PlainText);
    layout->addWidget(makeInfoRow(I18n::text("capture.afterCapture"), m_behaviorSummaryLabel, content));

    layout->addStretch(1);
    scroll->setWidget(content);
    return scroll;
}

QWidget* ControlWindow::createAboutPage()
{
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("controlAboutScrollArea"));
    scroll->setProperty("settingsScroll", true);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("settingsScrollContent"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(28, 16, 28, 24);
    layout->setSpacing(14);

    layout->addWidget(SettingsTheme::createAboutCard(
        m_repository.configurationFilePath(),
        I18n::text("app.descriptionShort"),
        content));

    layout->addStretch(1);
    scroll->setWidget(content);
    return scroll;
}

bool ControlWindow::isSettingsPage(Page page) const
{
    return page == Page::General || page == Page::CaptureSettings
        || page == Page::Storage || page == Page::Shortcuts || page == Page::Annotations;
}

void ControlWindow::navigateToPage(Page page)
{
    m_currentPageIndex = page;
    const bool leavingSettings = isSettingsPage(Page(static_cast<int>(m_stack->currentIndex())))
        && !isSettingsPage(page);
    if (leavingSettings && m_settingsPanel != nullptr) {
        // Revert theme preview and uncommitted fields when leaving settings via sidebar;
        // theme preview only stays after Aplicar/Salvar.
        m_settingsPanel->revertDrafts(m_settings);
    }

    for (const auto& pair : m_navButtons) {
        pair.second->setActive(pair.first == page);
    }
    m_pageTitleLabel->setText(pageTitleForControl(page));
    m_stack->setCurrentIndex(static_cast<int>(page));

    const bool settingsMode = isSettingsPage(page);
    m_settingsActionButtons->setVisible(settingsMode);
    m_quickCaptureButton->setVisible(!settingsMode);
    if (settingsMode) {
        m_footerStatusLabel->setText(I18n::text("settings.footerHint"));
    } else if (page == Page::About) {
        m_footerStatusLabel->setText(I18n::text("app.tagline"));
    } else {
        m_footerStatusLabel->setText(I18n::text("capture.readyStatus"));
    }
}

void ControlWindow::setCloseHidesToTray(bool hideInsteadOfQuit)
{
    m_closeHidesToTray = hideInsteadOfQuit;
}

void ControlWindow::applyTheme(const QString& themeSetting)
{
    m_colors = SettingsTheme::colorsForTheme(SettingsTheme::resolveIsLight(themeSetting));
    if (m_chromeRoot != nullptr) {
        m_chromeRoot->setStyleSheet(SettingsTheme::buildStyleSheet(m_colors));
    }
    if (m_titleBar != nullptr) {
        m_titleBar->setThemeColors(m_colors);
    }
    for (const auto& pair : m_navButtons) {
        pair.second->setThemeColors(m_colors);
    }
    for (QPushButton* modeButton : m_modeButtons) {
        static_cast<CaptureModeRowButton*>(modeButton)->setThemeColors(m_colors);
    }
    if (m_settingsPanel != nullptr) {
        m_settingsPanel->applyPreviewTheme(themeSetting);
    }
    for (QWidget* w : findChildren<QWidget*>(QStringLiteral("controlFolderIcon"))) {
        if (SmallVectorIcon* icon = dynamic_cast<SmallVectorIcon*>(w)) {
            icon->setColor(QColor(m_colors.textSecondary));
        }
    }
}

void ControlWindow::updateSettings(const ApplicationSettings& settings)
{
    m_settings = settings;
    m_settings.validate();
    if (m_settingsPanel != nullptr) {
        m_settingsPanel->loadSettings(m_settings);
    }
    refreshContent();
    applyTheme(m_settings.theme);
}

void ControlWindow::refreshContent()
{
    static_cast<CaptureModeRowButton*>(m_regionButton)->setShortcutText(m_settings.regionShortcut);
    static_cast<CaptureModeRowButton*>(m_windowButton)->setShortcutText(m_settings.windowShortcut);
    static_cast<CaptureModeRowButton*>(m_monitorButton)->setShortcutText(m_settings.monitorShortcut);
    static_cast<CaptureModeRowButton*>(m_screenButton)->setShortcutText(QString());
    static_cast<CaptureModeRowButton*>(m_fullButton)->setShortcutText(m_settings.fullShortcut);
    if (m_scrollingButton != nullptr) static_cast<CaptureModeRowButton*>(m_scrollingButton)->setShortcutText(QStringLiteral("Auto"));
    if (m_freezeButton != nullptr) static_cast<CaptureModeRowButton*>(m_freezeButton)->setShortcutText(m_settings.freezeShortcut);

    if (m_folderPathEdit != nullptr) {
        m_folderPathEdit->setText(ApplicationSettings::resolveSaveDirectory(m_settings.saveDirectory));
        m_folderPathEdit->setCursorPosition(0);
    }
    if (m_formatSummaryLabel != nullptr) {
        m_formatSummaryLabel->setText(formatSummaryText(m_settings));
    }
    if (m_behaviorSummaryLabel != nullptr) {
        m_behaviorSummaryLabel->setText(behaviorSummaryText(m_settings));
    }
}

void ControlWindow::openCapturesFolder()
{
    const QString folder = ApplicationSettings::resolveSaveDirectory(m_settings.saveDirectory);
    if (!QDir(folder).exists()) {
        SettingsTheme::showPlainMessage(this, QMessageBox::Warning, I18n::text("common.openFolder"),
                                        I18n::text("settings.folderDoesNotExist").arg(folder));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) {
        SettingsTheme::showPlainMessage(this, QMessageBox::Warning, I18n::text("common.openFolder"),
                                        I18n::text("settings.cannotOpenFolder").arg(folder));
    }
}

void ControlWindow::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_titleBar != nullptr) {
        m_titleBar->setMaximizedState(isMaximized());
    } else if (event->type() == QEvent::ApplicationPaletteChange) {
        const QString previewTheme = m_settingsPanel != nullptr ? m_settingsPanel->currentThemeSetting() : m_settings.theme;
        if (previewTheme == QStringLiteral("system")) {
            applyTheme(QStringLiteral("system"));
        }
    }
}

bool ControlWindow::confirmDraftDiscard()
{
    if (!isSettingsPage(Page(static_cast<int>(m_stack->currentIndex())))
        || !m_settingsPanel->hasUncommittedChanges()) {
        return true;
    }
    const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
        this, QMessageBox::Question, I18n::text("settings.unsavedTitle"),
        I18n::text("settings.unsavedDiscard"),
        QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
    return answer == QMessageBox::Discard;
}

void ControlWindow::closeEvent(QCloseEvent* event)
{
    if (!confirmDraftDiscard()) {
        event->ignore();
        return;
    }
    m_settingsPanel->revertDrafts(m_settings);
    if (m_closeHidesToTray) {
        event->ignore();
        hide();
        return;
    }
    event->accept();
    emit quitRequested();
}
