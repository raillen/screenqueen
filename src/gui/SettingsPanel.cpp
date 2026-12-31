#include "gui/SettingsPanel.h"
#include "gui/ColorPickerPopover.h"
#include "core/I18n.h"

#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/NiriConfiguration.h"
#include "core/ShortcutInstaller.h"
#include "core/DesktopEnvironment.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr int kRowMinHeight = 31;

class FolderIconWidget : public QWidget {
public:
    explicit FolderIconWidget(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(26, 26);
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
        SettingsTheme::paintIcon(painter, QRectF(5.0, 5.0, 16.0, 16.0), SettingsIconKind::Folder, m_color);
    }

private:
    QColor m_color { QStringLiteral("#c8ceda") };
};

} // namespace

SettingsPanel::SettingsPanel(const SettingsRepository& repository, const ApplicationSettings& settings,
                             QWidget* dialogParent, QObject* parent)
    : QObject(parent)
    , m_repository(repository)
    , m_settings(settings)
    , m_draftColor(settings.annotationColor)
    , m_colors(SettingsTheme::colorsForTheme(SettingsTheme::resolveIsLight(settings.theme)))
    , m_dialogParent(dialogParent)
{
    m_settings.validate();
    m_draftColor = m_settings.annotationColor;
    m_generalPage = createGeneralPage();
    m_capturePage = createCapturePage();
    m_storagePage = createStoragePage();
    m_shortcutsPage = createShortcutsPage();
    m_annotationsPage = createAnnotationsPage();
    loadFieldsFrom(m_settings);
    updateSystemDefaultStatus();
    applyTheme(m_settings.theme);
    checkShortcutWarning();
}

ApplicationSettings SettingsPanel::settings() const
{
    return m_settings;
}

bool SettingsPanel::hasUncommittedChanges() const
{
    ApplicationSettings collected;
    if (!collectSettings(&collected, nullptr)) {
        return true;
    }
    return collected.toJson() != m_settings.toJson();
}

QString SettingsPanel::currentThemeSetting() const
{
    return m_themeControl != nullptr ? m_themeControl->currentTheme() : m_settings.theme;
}

QWidget* SettingsPanel::makeScrollPage(const QString& objectName, QWidget** outContent)
{
    auto* scroll = new QScrollArea();
    scroll->setObjectName(objectName);
    scroll->setProperty("settingsScroll", true);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("settingsScrollContent"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(28, 8, 28, 24);
    layout->setSpacing(5);
    scroll->setWidget(content);
    *outContent = content;
    return scroll;
}

QWidget* SettingsPanel::makeSectionHeading(const QString& text, QWidget* parent)
{
    auto* heading = new QLabel(text, parent);
    heading->setObjectName(QStringLiteral("sectionHeading"));
    heading->setContentsMargins(0, 10, 0, 2);
    return heading;
}

QWidget* SettingsPanel::makeSettingRow(const QString& labelText, QWidget* control, QWidget* parent,
                                       const QString& subLabel, bool expandControl, QWidget* buddy)
{
    auto* row = new QWidget(parent);
    row->setMinimumHeight(kRowMinHeight);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(16);

    auto* textColumn = new QVBoxLayout();
    textColumn->setContentsMargins(0, 0, 0, 0);
    textColumn->setSpacing(2);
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
    textColumn->addWidget(label);
    if (!subLabel.isEmpty()) {
        auto* detail = new QLabel(subLabel, row);
        detail->setObjectName(QStringLiteral("mutedNote"));
        detail->setWordWrap(true);
        textColumn->addWidget(detail);
    }

    if (expandControl) {
        layout->addLayout(textColumn, 0);
        layout->addWidget(control, 1, Qt::AlignVCenter);
    } else {
        layout->addLayout(textColumn, 1);
        layout->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
    }
    return row;
}

QWidget* SettingsPanel::createGeneralPage()
{
    QWidget* content = nullptr;
    QWidget* scroll = makeScrollPage(QStringLiteral("generalScrollArea"), &content);
    auto* layout = qobject_cast<QVBoxLayout*>(content->layout());

    layout->addWidget(makeSectionHeading(I18n::text("settings.generalPreferences"), content));

    m_themeControl = new ThemeSegmentControl(content);
    m_themeControl->setObjectName(QStringLiteral("themeSegmentControl"));
    connect(m_themeControl, &ThemeSegmentControl::themeChanged, this, [this](const QString& theme) {
        if (!m_suppressFieldSignals) {
            emit themePreviewChanged(theme);
        }
    });
    layout->addWidget(makeSettingRow(I18n::text("settings.theme"), m_themeControl, content));

    m_languageCombo = new SettingsComboBox(content);
    m_languageCombo->setObjectName(QStringLiteral("languageCombo"));
    m_languageCombo->setMinimumWidth(180);
    m_languageCombo->addItem(QStringLiteral("Português (Brasil)"), QStringLiteral("pt_BR"));
    m_languageCombo->addItem(QStringLiteral("English (US)"), QStringLiteral("en_US"));
    m_languageCombo->setAccessibleName(I18n::text("settings.language"));
    connect(m_languageCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_suppressFieldSignals || m_languageCombo->currentData().toString().isEmpty()) {
            return;
        }
        I18n::setLanguage(m_languageCombo->currentData().toString());
        emit languageChanged(m_languageCombo->currentData().toString());
    });
    layout->addWidget(makeSettingRow(I18n::text("settings.language"), m_languageCombo, content));

    auto* startToggle = new ToggleSwitch(content);
    startToggle->setObjectName(QStringLiteral("startAutomaticallyCheck"));
    m_startAutomaticallyCheck = startToggle;
    m_toggleSwitches.append(startToggle);
    layout->addWidget(makeSettingRow(I18n::text("settings.autostart"), startToggle, content));

    auto* notificationsToggle = new ToggleSwitch(content);
    m_notificationsCheck = notificationsToggle;
    m_toggleSwitches.append(notificationsToggle);
    layout->addWidget(makeSettingRow(I18n::text("settings.notifications"), notificationsToggle, content));

    auto* trayToggle = new ToggleSwitch(content);
    m_trayCheck = trayToggle;
    m_toggleSwitches.append(trayToggle);
    layout->addWidget(makeSettingRow(
        I18n::text("settings.trayIcon"), trayToggle, content,
        I18n::text("settings.trayHint")));

    layout->addWidget(makeSectionHeading(I18n::text("settings.themeSystem"), content));
    m_systemDefaultStatusLabel = new QLabel(content);
    m_systemDefaultStatusLabel->setObjectName(QStringLiteral("systemDefaultStatusLabel"));
    m_systemDefaultStatusLabel->setTextFormat(Qt::PlainText);
    m_systemDefaultStatusLabel->setWordWrap(true);
    layout->addWidget(m_systemDefaultStatusLabel);

    auto* defaultButtons = new QWidget(content);
    auto* defaultButtonsLayout = new QHBoxLayout(defaultButtons);
    defaultButtonsLayout->setContentsMargins(0, 8, 0, 4);
    defaultButtonsLayout->setSpacing(8);
    m_enableSystemDefaultButton = new QPushButton(I18n::text("settings.setSystemDefault"), defaultButtons);
    m_enableSystemDefaultButton->setObjectName(QStringLiteral("enableSystemDefaultButton"));
    m_enableSystemDefaultButton->setProperty("buttonRole", QStringLiteral("secondary"));
    m_enableSystemDefaultButton->setCursor(Qt::PointingHandCursor);
    m_restoreSystemDefaultButton = new QPushButton(I18n::text("settings.restoreNativeCapture"), defaultButtons);
    m_restoreSystemDefaultButton->setObjectName(QStringLiteral("restoreSystemDefaultButton"));
    m_restoreSystemDefaultButton->setProperty("buttonRole", QStringLiteral("secondary"));
    m_restoreSystemDefaultButton->setCursor(Qt::PointingHandCursor);
    defaultButtonsLayout->addWidget(m_enableSystemDefaultButton);
    defaultButtonsLayout->addWidget(m_restoreSystemDefaultButton);
    defaultButtonsLayout->addStretch(1);
    layout->addWidget(defaultButtons);
    connect(m_enableSystemDefaultButton, &QPushButton::clicked, this, &SettingsPanel::enableSystemDefault);
    connect(m_restoreSystemDefaultButton, &QPushButton::clicked, this, &SettingsPanel::disableSystemDefault);

    layout->addStretch(1);
    return scroll;
}

QWidget* SettingsPanel::createCapturePage()
{
    QWidget* content = nullptr;
    QWidget* scroll = makeScrollPage(QStringLiteral("captureSettingsScrollArea"), &content);
    auto* layout = qobject_cast<QVBoxLayout*>(content->layout());

    layout->addWidget(makeSectionHeading(I18n::text("settings.captureBehavior"), content));

    auto* cursorToggle = new ToggleSwitch(content);
    m_includeCursorCheck = cursorToggle;
    m_toggleSwitches.append(cursorToggle);
    layout->addWidget(makeSettingRow(I18n::text("settings.includeCursor"), cursorToggle, content));

    auto* timerControl = new QWidget(content);
    auto* timerLayout = new QHBoxLayout(timerControl);
    timerLayout->setContentsMargins(0, 0, 0, 0);
    timerLayout->setSpacing(6);
    m_timerCombo = new SettingsComboBox(timerControl);
    m_timerCombo->setAccessibleName(I18n::text("settings.timer"));
    m_timerCombo->setMinimumWidth(116);
    m_timerCombo->addItem(I18n::text("capture.noDelay"), 0);
    m_timerCombo->addItem(QStringLiteral("3s"), 3);
    m_timerCombo->addItem(QStringLiteral("5s"), 5);
    m_timerCombo->addItem(QStringLiteral("10s"), 10);
    m_timerCombo->addItem(I18n::text("settings.customTimer"), -1);
    m_captureDelaySpin = new QSpinBox(timerControl);
    m_captureDelaySpin->setObjectName(QStringLiteral("captureDelaySpin"));
    m_captureDelaySpin->setAccessibleName(I18n::text("settings.delayAccessible"));
    m_captureDelaySpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_captureDelaySpin->setAlignment(Qt::AlignCenter);
    m_captureDelaySpin->setRange(0, 60);
    m_captureDelaySpin->setSuffix(QStringLiteral(" s"));
    m_captureDelaySpin->setFixedWidth(62);
    timerLayout->addWidget(m_timerCombo);
    timerLayout->addWidget(m_captureDelaySpin);
    connect(m_timerCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_updatingSyncedControls) {
            return;
        }
        const int value = m_timerCombo->currentData().toInt();
        if (value >= 0) {
            m_updatingSyncedControls = true;
            m_captureDelaySpin->setValue(value);
            m_updatingSyncedControls = false;
        }
    });
    connect(m_captureDelaySpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        if (!m_updatingSyncedControls) {
            syncTimerControlsFromSpin(value);
        }
    });
    layout->addWidget(makeSettingRow(I18n::text("settings.timer"), timerControl, content,
                                     QString(), false, m_timerCombo));

    auto* copyToggle = new ToggleSwitch(content);
    m_copyAfterCaptureCheck = copyToggle;
    m_toggleSwitches.append(copyToggle);
    layout->addWidget(makeSettingRow(
        I18n::text("settings.copyAuto"), copyToggle, content));

    auto* dimensionsToggle = new ToggleSwitch(content);
    dimensionsToggle->setObjectName(QStringLiteral("showDimensionsCheck"));
    m_showDimensionsCheck = dimensionsToggle;
    m_toggleSwitches.append(dimensionsToggle);
    layout->addWidget(makeSettingRow(
        I18n::text("settings.showDimensions"), dimensionsToggle, content));

    auto* editorToggle = new ToggleSwitch(content);
    editorToggle->setObjectName(QStringLiteral("openEditorCheck"));
    m_openEditorCheck = editorToggle;
    m_toggleSwitches.append(editorToggle);
    layout->addWidget(makeSettingRow(
        I18n::text("settings.openEditorAfter"), editorToggle, content));

    layout->addStretch(1);
    return scroll;
}

QWidget* SettingsPanel::createStoragePage()
{
    QWidget* content = nullptr;
    QWidget* scroll = makeScrollPage(QStringLiteral("storageScrollArea"), &content);
    auto* layout = qobject_cast<QVBoxLayout*>(content->layout());

    layout->addWidget(makeSectionHeading(I18n::text("settings.fileAndLocation"), content));

    auto* folderPill = new QWidget(content);
    folderPill->setObjectName(QStringLiteral("folderPickerPill"));
    folderPill->setAttribute(Qt::WA_StyledBackground, true);
    folderPill->setMinimumWidth(0);
    folderPill->setMaximumWidth(460);
    folderPill->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* folderLayout = new QHBoxLayout(folderPill);
    folderLayout->setContentsMargins(6, 0, 0, 0);
    folderLayout->setSpacing(4);
    auto* folderIcon = new FolderIconWidget(folderPill);
    folderIcon->setObjectName(QStringLiteral("folderIconWidget"));
    m_folderIconWidget = folderIcon;
    m_saveDirectoryEdit = new QLineEdit(folderPill);
    m_saveDirectoryEdit->setObjectName(QStringLiteral("settingsSaveDirectoryEdit"));
    m_saveDirectoryEdit->setAccessibleName(I18n::text("capture.defaultFolder"));
    m_saveDirectoryEdit->setMinimumWidth(0);
    auto* browseButton = new QPushButton(I18n::text("common.change"), folderPill);
    browseButton->setObjectName(QStringLiteral("folderChangeButton"));
    browseButton->setAccessibleName(I18n::text("settings.changeDefaultFolder"));
    browseButton->setCursor(Qt::PointingHandCursor);
    folderLayout->addWidget(folderIcon);
    folderLayout->addWidget(m_saveDirectoryEdit, 1);
    folderLayout->addWidget(browseButton);
    connect(browseButton, &QPushButton::clicked, this, &SettingsPanel::browseSaveDirectory);
    layout->addWidget(makeSettingRow(I18n::text("capture.defaultFolder"), folderPill, content,
                                     QString(), true, m_saveDirectoryEdit));

    m_imageFormatCombo = new SettingsComboBox(content);
    m_imageFormatCombo->setObjectName(QStringLiteral("imageFormatCombo"));
    m_imageFormatCombo->setMinimumWidth(196);
    m_imageFormatCombo->addItem(I18n::text("settings.pngRecommended"), QStringLiteral("png"));
    m_imageFormatCombo->addItem(QStringLiteral("JPEG"), QStringLiteral("jpeg"));
    m_imageFormatCombo->addItem(QStringLiteral("WebP"), QStringLiteral("webp"));
    layout->addWidget(makeSettingRow(I18n::text("settings.fileFormat"), m_imageFormatCombo, content));

    auto* qualityControl = new QWidget(content);
    auto* qualityLayout = new QHBoxLayout(qualityControl);
    qualityLayout->setContentsMargins(0, 0, 0, 0);
    qualityLayout->setSpacing(6);
    m_qualityCombo = new SettingsComboBox(qualityControl);
    m_qualityCombo->setAccessibleName(I18n::text("settings.quality"));
    m_qualityCombo->setMinimumWidth(122);
    m_qualityCombo->addItem(I18n::text("settings.qualityHigh"), 100);
    m_qualityCombo->addItem(I18n::text("settings.qualityGreat"), 92);
    m_qualityCombo->addItem(I18n::text("settings.qualityMedium"), 80);
    m_qualityCombo->addItem(I18n::text("settings.qualityCompact"), 65);
    m_qualityCombo->addItem(I18n::text("settings.qualityCustom"), -1);
    m_qualitySpin = new QSpinBox(qualityControl);
    m_qualitySpin->setAccessibleName(I18n::text("settings.qualitySpinAccessible"));
    m_qualitySpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_qualitySpin->setAlignment(Qt::AlignCenter);
    m_qualitySpin->setRange(1, 100);
    m_qualitySpin->setSuffix(QStringLiteral(" %"));
    m_qualitySpin->setFixedWidth(66);
    qualityLayout->addWidget(m_qualityCombo);
    qualityLayout->addWidget(m_qualitySpin);
    connect(m_qualityCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_updatingSyncedControls) {
            return;
        }
        const int value = m_qualityCombo->currentData().toInt();
        if (value > 0) {
            m_updatingSyncedControls = true;
            m_qualitySpin->setValue(value);
            m_updatingSyncedControls = false;
        }
    });
    connect(m_qualitySpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        if (!m_updatingSyncedControls) {
            syncQualityControlsFromSpin(value);
        }
    });
    connect(m_imageFormatCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        const bool isPng = m_imageFormatCombo->currentData().toString() == QStringLiteral("png");
        m_qualityCombo->setEnabled(!isPng);
        m_qualitySpin->setEnabled(!isPng);
        updatePreview();
    });
    layout->addWidget(makeSettingRow(I18n::text("settings.quality"), qualityControl, content,
                                     QString(), false, m_qualityCombo));

    auto* askSaveToggle = new ToggleSwitch(content);
    askSaveToggle->setObjectName(QStringLiteral("askWhereToSaveCheck"));
    m_askWhereToSaveCheck = askSaveToggle;
    m_toggleSwitches.append(askSaveToggle);
    layout->addWidget(makeSettingRow(
        I18n::text("settings.askWhereToSave"), askSaveToggle, content));

    m_fileNamePatternEdit = new QLineEdit(content);
    m_fileNamePatternEdit->setObjectName(QStringLiteral("fileNamePatternEdit"));
    m_fileNamePatternEdit->setMinimumWidth(260);
    m_fileNamePatternEdit->setToolTip(
        I18n::text("settings.fileNamePatternTip"));
    layout->addWidget(makeSettingRow(I18n::text("settings.fileNamePattern"), m_fileNamePatternEdit, content));

    m_previewLabel = new QLabel(content);
    m_previewLabel->setObjectName(QStringLiteral("mutedNote"));
    m_previewLabel->setTextFormat(Qt::PlainText);
    m_previewLabel->setWordWrap(true);
    m_previewLabel->setMinimumWidth(0);
    m_previewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_previewLabel->setAlignment(Qt::AlignRight);
    layout->addWidget(m_previewLabel);
    connect(m_fileNamePatternEdit, &QLineEdit::textChanged, this, [this]() {
        if (!m_suppressFieldSignals) {
            updatePreview();
        }
    });
    connect(m_saveDirectoryEdit, &QLineEdit::textChanged, this, [this]() {
        if (!m_suppressFieldSignals) {
            updatePreview();
        }
    });

    layout->addStretch(1);
    return scroll;
}

QWidget* SettingsPanel::createShortcutsPage()
{
    QWidget* content = nullptr;
    QWidget* scroll = makeScrollPage(QStringLiteral("shortcutsScrollArea"), &content);
    auto* layout = qobject_cast<QVBoxLayout*>(content->layout());

    const QString desktopLabel = DesktopEnvironment::displayName(DesktopEnvironment::detectKind());
    layout->addWidget(makeSectionHeading(I18n::text("settings.deShortcuts").arg(desktopLabel), content));

    auto makeShortcutRow = [this, content](const QString& label, const QString& placeholder,
                                           QLineEdit** outEdit,
                                           const QString& objectName = QString()) {
        auto* row = new QWidget(content);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 4, 0, 4);
        rowLayout->setSpacing(16);

        auto* leftColumn = new QVBoxLayout();
        leftColumn->setContentsMargins(0, 0, 0, 0);
        leftColumn->setSpacing(4);
        auto* titleLabel = new QLabel(label, row);
        titleLabel->setObjectName(QStringLiteral("rowLabel"));
        auto* badge = new KeycapBadgeRow(row);
        leftColumn->addWidget(titleLabel);
        leftColumn->addWidget(badge, 0, Qt::AlignLeft);

        auto* edit = new QLineEdit(row);
        if (!objectName.isEmpty()) {
            edit->setObjectName(objectName);
        }
        edit->setPlaceholderText(placeholder);
        edit->setFixedWidth(190);
        titleLabel->setBuddy(edit);
        edit->setAccessibleName(label);
        connect(edit, &QLineEdit::textChanged, this, [this, badge](const QString& text) {
            badge->setShortcut(text);
        });
        m_themedKeycaps.append(badge);
        *outEdit = edit;

        rowLayout->addLayout(leftColumn, 1);
        rowLayout->addWidget(edit, 0, Qt::AlignRight | Qt::AlignVCenter);
        return row;
    };

    layout->addWidget(makeShortcutRow(I18n::text("capture.region"), QStringLiteral("Ctrl+Shift+1"),
                                      &m_regionShortcutEdit, QStringLiteral("regionShortcutEdit")));
    layout->addWidget(makeShortcutRow(I18n::text("capture.window"), QStringLiteral("Ctrl+Shift+W"),
                                      &m_windowShortcutEdit, QStringLiteral("windowShortcutEdit")));
    layout->addWidget(makeShortcutRow(I18n::text("capture.monitor"), QStringLiteral("Ctrl+Shift+3"),
                                      &m_monitorShortcutEdit, QStringLiteral("monitorShortcutEdit")));
    layout->addWidget(makeShortcutRow(I18n::text("capture.allScreens"), QStringLiteral("Ctrl+Shift+4"),
                                      &m_fullShortcutEdit, QStringLiteral("fullShortcutEdit")));
    layout->addWidget(makeShortcutRow(I18n::text("settings.openAppAction"), QStringLiteral("Ctrl+Shift+0"),
                                      &m_openShortcutEdit, QStringLiteral("openShortcutEdit")));
    layout->addWidget(makeShortcutRow(I18n::text("capture.freezeMode"), QStringLiteral("F9"),
                                      &m_freezeShortcutEdit, QStringLiteral("freezeShortcutEdit")));

    auto* note = new QLabel(
        I18n::text("settings.shortcutSyntaxHint"),
        content);
    if (DesktopEnvironment::shortcutDesktopFor(DesktopEnvironment::detectKind()) != ShortcutDesktopKind::Niri) {
        note->setText(I18n::text("settings.deShortcutSyntaxHint"));
    }
    note->setObjectName(QStringLiteral("mutedNote"));
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* buttonsRow = new QWidget(content);
    auto* buttonsLayout = new QHBoxLayout(buttonsRow);
    buttonsLayout->setContentsMargins(0, 10, 0, 6);
    buttonsLayout->setSpacing(8);
    auto* installButton = new QPushButton(I18n::text("settings.installDeShortcuts"), buttonsRow);
    installButton->setObjectName(QStringLiteral("secondaryActionButton"));
    installButton->setCursor(Qt::PointingHandCursor);
    auto* removeButton = new QPushButton(I18n::text("settings.removeDeShortcuts"), buttonsRow);
    removeButton->setObjectName(QStringLiteral("secondaryActionButton"));
    removeButton->setCursor(Qt::PointingHandCursor);
    buttonsLayout->addWidget(installButton);
    buttonsLayout->addWidget(removeButton);
    buttonsLayout->addStretch(1);
    layout->addWidget(buttonsRow);
    connect(installButton, &QPushButton::clicked, this, &SettingsPanel::installShortcuts);
    connect(removeButton, &QPushButton::clicked, this, &SettingsPanel::removeShortcuts);

    m_shortcutStatusLabel = new QLabel(content);
    m_shortcutStatusLabel->setObjectName(QStringLiteral("mutedNote"));
    m_shortcutStatusLabel->setTextFormat(Qt::PlainText);
    m_shortcutStatusLabel->setWordWrap(true);
    layout->addWidget(m_shortcutStatusLabel);

    layout->addWidget(makeSectionHeading(I18n::text("settings.internalShortcutsHeading"), content));
    auto* internalHint = new QLabel(
        I18n::text("settings.internalShortcutsHint"),
        content);
    internalHint->setObjectName(QStringLiteral("mutedNote"));
    internalHint->setWordWrap(true);
    layout->addWidget(internalHint);

    layout->addStretch(1);
    return scroll;
}

QWidget* SettingsPanel::createAnnotationsPage()
{
    QWidget* content = nullptr;
    QWidget* scroll = makeScrollPage(QStringLiteral("annotationsScrollArea"), &content);
    auto* layout = qobject_cast<QVBoxLayout*>(content->layout());

    layout->addWidget(makeSectionHeading(I18n::text("settings.defaultAppearance"), content));

    auto* colorRow = new QWidget(content);
    auto* colorLayout = new QHBoxLayout(colorRow);
    colorLayout->setContentsMargins(0, 0, 0, 0);
    colorLayout->setSpacing(8);
    m_colorHexLabel = new QLabel(colorRow);
    m_colorHexLabel->setObjectName(QStringLiteral("mutedNote"));
    m_colorButton = new QToolButton(colorRow);
    m_colorButton->setAutoRaise(true);
    m_colorButton->setCursor(Qt::PointingHandCursor);
    m_colorButton->setToolTip(I18n::text("settings.chooseInitialColor"));
    colorLayout->addWidget(m_colorHexLabel);
    colorLayout->addWidget(m_colorButton);
    auto* picker = new ColorPickerPopover(m_dialogParent);
    connect(picker, &ColorPickerPopover::colorChanged, this, [this](const QColor& selected) {
        if (!selected.isValid()) return;
        m_draftColor = selected;
        updateColorButton();
    });
    connect(picker, &ColorPickerPopover::closeRequested, this, [picker]() { picker->hide(); });
    connect(m_colorButton, &QToolButton::clicked, this, [this, picker]() {
        if (picker->isVisible()) {
            picker->hide();
            return;
        }
        picker->setColor(m_draftColor);
        picker->adjustSize();
        QRect avail = m_dialogParent->screen() != nullptr ? m_dialogParent->screen()->availableGeometry() : m_colorButton->screen()->availableGeometry();
        QPoint globalPos = m_colorButton->mapToGlobal(QPoint(0, m_colorButton->height() + 6));
        int x = globalPos.x();
        if (x + picker->width() > avail.right() - 8) x = avail.right() - picker->width() - 8;
        x = std::max(x, avail.left() + 8);
        int y = globalPos.y();
        if (y + picker->height() > avail.bottom() - 8) y = m_colorButton->mapToGlobal(QPoint(0, -picker->height() - 8)).y();
        picker->move(x, std::max(y, avail.top() + 8));
        picker->show();
        picker->raise();
    });
    layout->addWidget(makeSettingRow(I18n::text("settings.initialColor"), colorRow, content));

    m_annotationWidthSpin = new QSpinBox(content);
    m_annotationWidthSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_annotationWidthSpin->setAlignment(Qt::AlignCenter);
    m_annotationWidthSpin->setRange(1, 40);
    m_annotationWidthSpin->setSuffix(QStringLiteral(" px"));
    m_annotationWidthSpin->setFixedWidth(72);
    layout->addWidget(makeSettingRow(I18n::text("settings.initialStroke"), m_annotationWidthSpin, content));

    layout->addWidget(makeSectionHeading(I18n::text("settings.toolShortcutsHeading"), content));
    auto* gridCard = new QWidget(content);
    gridCard->setObjectName(QStringLiteral("infoCard"));
    gridCard->setAttribute(Qt::WA_StyledBackground, true);
    auto* grid = new QGridLayout(gridCard);
    grid->setContentsMargins(14, 12, 14, 12);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(2, 1);

    const QVector<QPair<QString, QString>> tools = {
        {I18n::text("tool.name.selectMove"), QStringLiteral("V")},
        {I18n::text("tool.name.pen"), QStringLiteral("P")},
        {I18n::text("tool.name.highlighter"), QStringLiteral("H")},
        {I18n::text("tool.name.arrow"), QStringLiteral("A")},
        {I18n::text("tool.name.line"), QStringLiteral("L")},
        {I18n::text("tool.name.rectangle"), QStringLiteral("R")},
        {I18n::text("tool.name.ellipse"), QStringLiteral("E")},
        {I18n::text("tool.name.text"), QStringLiteral("T")},
        {I18n::text("tool.name.markerNumbered"), QStringLiteral("M")},
        {I18n::text("tool.pixelateVisual"), QStringLiteral("X")},
        {I18n::text("tool.blurVisual"), QStringLiteral("B")},
        {I18n::text("tool.name.resetArea"), QStringLiteral("C")},
    };
    for (int index = 0; index < tools.size(); ++index) {
        const int column = (index >= 6) ? 2 : 0;
        const int row = index % 6;
        auto* label = new QLabel(tools.at(index).first, gridCard);
        label->setObjectName(QStringLiteral("rowLabel"));
        label->setWordWrap(true);
        auto* badge = new KeycapBadgeRow(gridCard);
        badge->setShortcut(tools.at(index).second);
        m_themedKeycaps.append(badge);
        grid->addWidget(label, row, column);
        grid->addWidget(badge, row, column + 1, Qt::AlignRight);
    }
    layout->addWidget(gridCard);
    layout->addStretch(1);
    return scroll;
}

void SettingsPanel::applyPreviewTheme(const QString& themeSetting)
{
    applyTheme(themeSetting);
}

void SettingsPanel::loadSettings(const ApplicationSettings& settings)
{
    m_settings = settings;
    m_settings.validate();
    loadFieldsFrom(m_settings);
    updateSystemDefaultStatus();
    applyTheme(m_settings.theme);
    checkShortcutWarning();
}

void SettingsPanel::applyTheme(const QString& themeSetting)
{
    m_colors = SettingsTheme::colorsForTheme(SettingsTheme::resolveIsLight(themeSetting));
    if (m_themeControl != nullptr) {
        m_themeControl->setThemeColors(m_colors);
    }
    for (ToggleSwitch* toggle : m_toggleSwitches) {
        toggle->setThemeColors(m_colors);
    }
    for (KeycapBadgeRow* badge : m_themedKeycaps) {
        badge->setThemeColors(m_colors);
    }
    for (QComboBox* combo : {m_timerCombo, m_imageFormatCombo, m_qualityCombo}) {
        if (auto* styled = qobject_cast<SettingsComboBox*>(combo)) {
            styled->setThemeColors(m_colors);
        }
    }
    if (auto* folderIcon = dynamic_cast<FolderIconWidget*>(m_folderIconWidget)) {
        folderIcon->setColor(QColor(m_colors.textSecondary));
    }
    updateColorButton();
    applyShortcutWarningStyle();
}

void SettingsPanel::loadFieldsFrom(const ApplicationSettings& source)
{
    m_suppressFieldSignals = true;
    m_draftColor = source.annotationColor;
    m_saveDirectoryEdit->setText(source.saveDirectory);
    m_saveDirectoryEdit->setCursorPosition(0);
    m_fileNamePatternEdit->setText(source.fileNamePattern);
    m_fileNamePatternEdit->setCursorPosition(0);
    const int formatIndex = m_imageFormatCombo->findData(source.imageFormat);
    m_imageFormatCombo->setCurrentIndex(formatIndex >= 0 ? formatIndex : 0);

    m_updatingSyncedControls = true;
    m_qualitySpin->setValue(source.imageQuality);
    m_captureDelaySpin->setValue(source.captureDelaySeconds);
    m_updatingSyncedControls = false;
    syncQualityControlsFromSpin(source.imageQuality);
    syncTimerControlsFromSpin(source.captureDelaySeconds);

    const bool isPng = source.imageFormat == QStringLiteral("png");
    m_qualityCombo->setEnabled(!isPng);
    m_qualitySpin->setEnabled(!isPng);

    m_themeControl->setCurrentTheme(source.theme);
    if (m_languageCombo != nullptr) {
        const int langIndex = m_languageCombo->findData(source.language);
        m_languageCombo->setCurrentIndex(langIndex >= 0 ? langIndex : 0);
    }
    m_includeCursorCheck->setChecked(source.includeCursor);
    m_copyAfterCaptureCheck->setChecked(source.copyAfterCapture);
    m_openEditorCheck->setChecked(source.openEditorAfterCapture);
    m_showDimensionsCheck->setChecked(source.showSelectionDimensions);
    m_askWhereToSaveCheck->setChecked(source.askWhereToSave);
    m_notificationsCheck->setChecked(source.notificationsEnabled);
    m_startAutomaticallyCheck->setChecked(source.startAutomatically);
    m_trayCheck->setChecked(source.trayEnabled);
    m_annotationWidthSpin->setValue(source.annotationWidth);
    m_regionShortcutEdit->setText(source.regionShortcut);
    m_windowShortcutEdit->setText(source.windowShortcut);
    m_monitorShortcutEdit->setText(source.monitorShortcut);
    m_fullShortcutEdit->setText(source.fullShortcut);
    m_openShortcutEdit->setText(source.openShortcut);
    if (m_freezeShortcutEdit != nullptr) m_freezeShortcutEdit->setText(source.freezeShortcut);
    m_suppressFieldSignals = false;
    updateColorButton();
    updatePreview();
}

void SettingsPanel::setShortcutStatus(const QString& message, bool isWarning)
{
    if (m_shortcutStatusLabel == nullptr) {
        return;
    }
    m_shortcutStatusLabel->setText(message);
    m_shortcutWarningMessage = message;
    m_shortcutWarningActive = isWarning;
    applyShortcutWarningStyle();
}

void SettingsPanel::applyShortcutWarningStyle()
{
    if (m_shortcutStatusLabel == nullptr) {
        return;
    }
    if (m_shortcutWarningMessage.isEmpty() || !m_shortcutWarningActive) {
        m_shortcutStatusLabel->setStyleSheet(QString());
        return;
    }
    const QString warningColor = m_colors.isLight ? QStringLiteral("#b45309") : QStringLiteral("#ffb020");
    m_shortcutStatusLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(warningColor));
}

void SettingsPanel::checkShortcutWarning()
{
    if (m_shortcutStatusLabel == nullptr) {
        return;
    }
    m_shortcutWarningActive = false;
    m_shortcutWarningMessage.clear();
    QFile configurationFile(NiriConfiguration::configFilePath());
    if (configurationFile.open(QIODevice::ReadOnly)) {
        const QString configurationText = QString::fromUtf8(configurationFile.readAll());
        configurationFile.close();
        if (NiriConfiguration::hasShortcutBlock(configurationText)
            && !NiriConfiguration::isShortcutBlockInsideBinds(configurationText)) {
            m_shortcutWarningActive = true;
            m_shortcutWarningMessage = I18n::text("settings.shortcutBlockOutsideBinds");
        }
    }
    setShortcutStatus(m_shortcutWarningMessage, m_shortcutWarningActive);
}

void SettingsPanel::resetToDefaults()
{
    const ApplicationSettings defaults = ApplicationSettings::createDefault();
    loadFieldsFrom(defaults);
    emit themePreviewChanged(defaults.theme);
    emit statusMessageChanged(I18n::text("settings.resetLoaded"));
}

void SettingsPanel::revertDrafts(const ApplicationSettings& committed)
{
    m_settings = committed;
    loadFieldsFrom(m_settings);
    emit themePreviewChanged(m_settings.theme);
}

bool SettingsPanel::saveChanges()
{
    ApplicationSettings updated;
    QString error;
    if (!collectSettings(&updated, &error)) {
        SettingsTheme::showPlainMessage(m_dialogParent, QMessageBox::Warning,
                                        I18n::text("settings.invalidTitle"), error);
        return false;
    }
    QString autostartError;
    if (!persistSettings(updated, true, &autostartError)) {
        return false;
    }
    m_settings = updated;
    loadFieldsFrom(m_settings);
    emit themePreviewChanged(m_settings.theme);
    emit settingsApplied(m_settings);
    emit statusMessageChanged(autostartError.isEmpty()
                                  ? I18n::text("settings.savedOk")
                                  : I18n::text("settings.savedAutostartWarning"));
    return true;
}

void SettingsPanel::applySettings()
{
    saveChanges();
}

void SettingsPanel::saveSettings()
{
    if (saveChanges()) {
        emit requestCloseSettings();
    }
}

void SettingsPanel::syncTimerControlsFromSpin(int seconds)
{
    m_updatingSyncedControls = true;
    const int matchIndex = m_timerCombo->findData(seconds);
    m_timerCombo->setCurrentIndex(matchIndex >= 0 ? matchIndex : m_timerCombo->findData(-1));
    m_updatingSyncedControls = false;
}

void SettingsPanel::syncQualityControlsFromSpin(int quality)
{
    m_updatingSyncedControls = true;
    const int matchIndex = m_qualityCombo->findData(quality);
    m_qualityCombo->setCurrentIndex(matchIndex >= 0 ? matchIndex : m_qualityCombo->findData(-1));
    m_updatingSyncedControls = false;
}

void SettingsPanel::updatePreview()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QString base = FileNaming::formatTimestampedName(m_fileNamePatternEdit->text(), now);
    const QString extension = FileNaming::extensionForFormat(m_imageFormatCombo->currentData().toString());
    const QString fullPreview = I18n::text("settings.previewPrefix")
                                    .arg(ApplicationSettings::resolveSaveDirectory(m_saveDirectoryEdit->text()),
                                         base, extension);
    m_previewLabel->setText(fullPreview);
    m_previewLabel->setToolTip(QStringLiteral("<qt>%1</qt>").arg(fullPreview.toHtmlEscaped()));
}

void SettingsPanel::updateColorButton()
{
    QPixmap swatch(44, 44);
    swatch.fill(Qt::transparent);
    QPainter painter(&swatch);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(m_colors.borderStrong), 2.0));
    painter.setBrush(m_draftColor);
    painter.drawRoundedRect(QRectF(2, 2, 40, 40), 10, 10);
    painter.end();
    swatch.setDevicePixelRatio(2.0);
    m_colorButton->setIcon(QIcon(swatch));
    m_colorButton->setIconSize(QSize(22, 22));
    if (m_colorHexLabel != nullptr) {
        m_colorHexLabel->setText(m_draftColor.name(
            m_draftColor.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb).toUpper());
    }
}

void SettingsPanel::browseSaveDirectory()
{
    const QString initial = ApplicationSettings::resolveSaveDirectory(m_saveDirectoryEdit->text());
    const QString directory = QFileDialog::getExistingDirectory(
        m_dialogParent, I18n::text("settings.browseFolderTitle"), initial);
    if (!directory.isEmpty()) {
        m_saveDirectoryEdit->setText(directory);
        m_saveDirectoryEdit->setCursorPosition(0);
    }
}

void SettingsPanel::installShortcuts()
{
    ShortcutBindings bindings;
    bindings.region = m_regionShortcutEdit->text().trimmed();
    bindings.window = m_windowShortcutEdit->text().trimmed();
    bindings.monitor = m_monitorShortcutEdit->text().trimmed();
    bindings.full = m_fullShortcutEdit->text().trimmed();
    bindings.open = m_openShortcutEdit->text().trimmed();
    if (m_freezeShortcutEdit != nullptr) bindings.freeze = m_freezeShortcutEdit->text().trimmed();

    const QStringList validationErrors = NiriConfiguration::validateShortcutBindings(bindings);
    if (!validationErrors.isEmpty()) {
        setShortcutStatus(validationErrors.join(QStringLiteral("\n")), true);
        return;
    }
    const ShortcutInstallResult result = ShortcutInstaller::install(
        bindings, QCoreApplication::applicationFilePath());
    updateSystemDefaultStatus();
    setShortcutStatus(result.message, !result.success);
    SettingsTheme::showPlainMessage(
        m_dialogParent, result.success ? QMessageBox::Information : QMessageBox::Warning,
        result.success ? I18n::text("settings.shortcutsInstalled") : I18n::text("settings.niriShortcutsDialog"),
        result.message);
}

void SettingsPanel::removeShortcuts()
{
    const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
        m_dialogParent, QMessageBox::Question, I18n::text("settings.removeShortcutsTitle"),
        I18n::text("settings.removeShortcutsConfirm"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    const ShortcutInstallResult result = ShortcutInstaller::remove();
    updateSystemDefaultStatus();
    setShortcutStatus(result.message, !result.success);
    SettingsTheme::showPlainMessage(
        m_dialogParent, result.success ? QMessageBox::Information : QMessageBox::Warning,
        result.success ? I18n::text("settings.shortcutsRemoved") : I18n::text("settings.niriShortcutsDialog"),
        result.message);
}

void SettingsPanel::updateSystemDefaultStatus()
{
    if (m_systemDefaultStatusLabel == nullptr) {
        return;
    }
    QString error;
    if (DesktopEnvironment::shortcutDesktopFor(DesktopEnvironment::detectKind()) != ShortcutDesktopKind::Niri
        && !QFileInfo::exists(NiriConfiguration::configFilePath())) {
        m_systemDefaultStatusLabel->setText(I18n::text("settings.defaultNonNiri").arg(DesktopEnvironment::displayName(DesktopEnvironment::detectKind())));
        m_enableSystemDefaultButton->setEnabled(false);
        m_restoreSystemDefaultButton->setEnabled(false);
        return;
    }
    const bool active = ShortcutInstaller::isSystemDefaultInstalled(QString(), &error);
    if (!error.isEmpty()) {
        m_systemDefaultStatusLabel->setText(
            I18n::text("settings.defaultReadError").arg(error));
        m_enableSystemDefaultButton->setEnabled(false);
        m_restoreSystemDefaultButton->setEnabled(false);
        return;
    }
    if (active) {
        m_systemDefaultStatusLabel->setText(I18n::text("settings.defaultActive"));
    } else {
        m_systemDefaultStatusLabel->setText(I18n::text("settings.defaultInactive"));
    }
    m_enableSystemDefaultButton->setEnabled(!active);
    m_restoreSystemDefaultButton->setEnabled(active);
}

void SettingsPanel::enableSystemDefault()
{
    const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
        m_dialogParent, QMessageBox::Question, I18n::text("settings.systemDefaultDialogTitle"),
        I18n::text("settings.systemDefaultConfirm"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    const ShortcutInstallResult result = ShortcutInstaller::installSystemDefault(
        QCoreApplication::applicationFilePath());
    updateSystemDefaultStatus();
    checkShortcutWarning();
    SettingsTheme::showPlainMessage(
        m_dialogParent, result.success ? QMessageBox::Information : QMessageBox::Warning,
        I18n::text("settings.systemDefaultDialogTitle"), result.message);
}

void SettingsPanel::disableSystemDefault()
{
    const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
        m_dialogParent, QMessageBox::Question, I18n::text("settings.restoreNativeCapture"),
        I18n::text("settings.restoreNativeConfirm"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    const ShortcutInstallResult result = ShortcutInstaller::removeSystemDefault();
    updateSystemDefaultStatus();
    checkShortcutWarning();
    SettingsTheme::showPlainMessage(
        m_dialogParent, result.success ? QMessageBox::Information : QMessageBox::Warning,
        result.success ? I18n::text("msg.nativeRestoredTitle") : I18n::text("settings.restoreNativeCapture"),
        result.message);
}

bool SettingsPanel::collectSettings(ApplicationSettings* settings, QString* errorMessage) const
{
    ApplicationSettings updated = m_settings;
    updated.annotationColor = m_draftColor;
    updated.saveDirectory = m_saveDirectoryEdit->text();
    updated.fileNamePattern = m_fileNamePatternEdit->text();
    updated.imageFormat = m_imageFormatCombo->currentData().toString();
    updated.imageQuality = m_qualitySpin->value();
    updated.captureDelaySeconds = m_captureDelaySpin->value();
    updated.theme = m_themeControl->currentTheme();
    if (m_languageCombo != nullptr) {
        updated.language = m_languageCombo->currentData().toString();
    }
    updated.includeCursor = m_includeCursorCheck->isChecked();
    updated.copyAfterCapture = m_copyAfterCaptureCheck->isChecked();
    updated.openEditorAfterCapture = m_openEditorCheck->isChecked();
    updated.showSelectionDimensions = m_showDimensionsCheck->isChecked();
    updated.askWhereToSave = m_askWhereToSaveCheck->isChecked();
    updated.notificationsEnabled = m_notificationsCheck->isChecked();
    updated.startAutomatically = m_startAutomaticallyCheck->isChecked();
    updated.trayEnabled = m_trayCheck->isChecked();
    updated.annotationWidth = m_annotationWidthSpin->value();
    updated.regionShortcut = m_regionShortcutEdit->text().trimmed();
    updated.windowShortcut = m_windowShortcutEdit->text().trimmed();
    updated.monitorShortcut = m_monitorShortcutEdit->text().trimmed();
    updated.fullShortcut = m_fullShortcutEdit->text().trimmed();
    updated.openShortcut = m_openShortcutEdit->text().trimmed();
    if (m_freezeShortcutEdit != nullptr) updated.freezeShortcut = m_freezeShortcutEdit->text().trimmed();
    updated.validate();

    const QStringList shortcutErrors = NiriConfiguration::validateShortcutBindings({
        updated.regionShortcut, updated.windowShortcut, updated.monitorShortcut, updated.fullShortcut,
        updated.openShortcut, updated.freezeShortcut});
    if (!shortcutErrors.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = shortcutErrors.join(QStringLiteral("\n"));
        }
        return false;
    }

    *settings = updated;
    return true;
}

bool SettingsPanel::persistSettings(const ApplicationSettings& updated, bool showWarnings, QString* autostartError)
{
    QString error;
    if (!m_repository.save(updated, &error)) {
        SettingsTheme::showPlainMessage(m_dialogParent, QMessageBox::Critical,
                                        I18n::text("common.saveSettings"), error);
        return false;
    }

    if (!DesktopIntegration::setAutostartEnabled(updated.startAutomatically,
                                                 QCoreApplication::applicationFilePath(), &error)) {
        if (autostartError != nullptr) {
            *autostartError = error;
        }
        if (showWarnings) {
            SettingsTheme::showPlainMessage(
                m_dialogParent, QMessageBox::Warning, I18n::text("settings.autostart"),
                I18n::text("settings.autostartFailedMsg").arg(error));
        }
    }
    return true;
}
