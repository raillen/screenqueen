#include "gui/EditorWindow.h"
#include "gui/ColorPickerPopover.h"
#include "core/I18n.h"

#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "gui/AnnotationCanvas.h"
#include "gui/SaveFileDialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QDateTime>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QSaveFile>
#include <QSlider>
#include <QSplitter>
#include <QTimer>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QCloseEvent>
#include <QEvent>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QScreen>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QIcon makeVectorActionIcon(OverlayIconKind kind, const QColor& color)
{
    QPixmap pixmap(36, 36);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    OverlayStyle::paintVectorIcon(painter, QRectF(4.0, 4.0, 28.0, 28.0), kind, color);
    painter.end();
    pixmap.setDevicePixelRatio(2.0);
    return QIcon(pixmap);
}

OverlayIconKind iconForTool(AnnotationTool tool)
{
    switch (tool) {
    case AnnotationTool::Select: return OverlayIconKind::SelectPointer;
    case AnnotationTool::Pen: return OverlayIconKind::Pen;
    case AnnotationTool::Highlighter: return OverlayIconKind::Highlighter;
    case AnnotationTool::Line: return OverlayIconKind::Line;
    case AnnotationTool::Arrow: return OverlayIconKind::Arrow;
    case AnnotationTool::Rectangle: return OverlayIconKind::Rectangle;
    case AnnotationTool::Ellipse: return OverlayIconKind::Ellipse;
    case AnnotationTool::Text: return OverlayIconKind::Text;
    case AnnotationTool::Marker: return OverlayIconKind::Marker;
    case AnnotationTool::Pixelate: return OverlayIconKind::Pixelate;
    case AnnotationTool::Blur: return OverlayIconKind::Blur;
    case AnnotationTool::Crop: return OverlayIconKind::Crop;
    }
    return OverlayIconKind::Pen;
}

} // namespace

EditorWindow::EditorWindow(const QImage& image, const QString& initialPath,
                           const ApplicationSettings& settings, bool pendingCapture,
                           QWidget* parent)
    : QMainWindow(parent)
    , m_settings(settings)
    , m_colors(SettingsTheme::colorsForTheme(SettingsTheme::resolveIsLight(settings.theme)))
    , m_currentPath(initialPath)
    , m_dirty(pendingCapture)
{
    m_settings.validate();
    setObjectName(QStringLiteral("editorWindow"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    SettingsTheme::installFramelessResizeSupport(this);
    setMinimumSize(760, 520);
    setWindowIcon(QIcon(QStringLiteral(":/icons/screenqueen.svg")));

    m_canvas = new AnnotationCanvas(this);
    setCentralWidget(m_canvas);

    createActions();
    createInterface();
    applyTheme(m_settings.theme);

    m_canvas->setColor(m_settings.annotationColor);
    m_canvas->setStrokeWidth(m_settings.annotationWidth);
    m_widthSpin->setValue(m_settings.annotationWidth);
    updateColorButton();

    m_canvas->setImage(image);
    m_dirty = pendingCapture;
    updateTitle();
    updateActions();
    updateCursorHint();

    connect(m_canvas, &AnnotationCanvas::annotationsChanged, this, [this]() {
        m_dirty = true;
        updateTitle();
        updateActions();
    });
    connect(m_canvas, &AnnotationCanvas::viewChanged, this, [this]() {
        m_zoomLabel->setText(I18n::text("msg.dimensionsPxZoom")
                                 .arg(m_canvas->image().width())
                                 .arg(m_canvas->image().height())
                                 .arg(m_canvas->zoomDescription()));
    });

    QScreen* screen = QGuiApplication::primaryScreen();
    int preferredWidth = image.width() + 80;
    int preferredHeight = image.height() + 160;
    if (screen != nullptr) {
        const QRect available = screen->availableGeometry();
        preferredWidth = std::min(preferredWidth, available.width() - 80);
        preferredHeight = std::min(preferredHeight, available.height() - 80);
    }
    resize(std::max(760, preferredWidth), std::max(560, preferredHeight));

    m_zoomLabel->setText(I18n::text("msg.dimensionsPxZoom")
                             .arg(image.width())
                             .arg(image.height())
                             .arg(m_canvas->zoomDescription()));
}

QString EditorWindow::currentFilePath() const
{
    return m_currentPath;
}

void EditorWindow::createActions()
{
    m_saveAction = new QAction(I18n::text("common.save"), this);
    m_saveAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+S")));
    m_saveAction->setShortcutContext(Qt::WindowShortcut);
    m_saveAction->setToolTip(I18n::text("tool.saveTooltip"));
    m_actionIcons.append({m_saveAction, OverlayIconKind::Save});
    connect(m_saveAction, &QAction::triggered, this, [this]() { saveRequested(false); });

    m_saveAsAction = new QAction(I18n::text("common.saveAs"), this);
    m_saveAsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    m_saveAsAction->setShortcutContext(Qt::WindowShortcut);
    m_saveAsAction->setToolTip(I18n::text("tool.saveAsTooltip"));
    connect(m_saveAsAction, &QAction::triggered, this, [this]() { saveRequested(true); });

    m_copyAction = new QAction(I18n::text("common.copy"), this);
    m_copyAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+C")));
    m_actionIcons.append({m_copyAction, OverlayIconKind::Copy});
    connect(m_copyAction, &QAction::triggered, this, [this]() {
        QString error;
        if (!DesktopIntegration::copyImageToClipboard(m_canvas->flattenedImage(), &error)) {
            SettingsTheme::showPlainMessage(this, QMessageBox::Warning, I18n::text("common.copy"), error);
            return;
        }
        statusBar()->showMessage(I18n::text("editor.copiedImage"), 3000);
    });

    m_undoAction = new QAction(I18n::text("common.undo"), this);
    m_undoAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Z")));
    m_actionIcons.append({m_undoAction, OverlayIconKind::Undo});
    connect(m_undoAction, &QAction::triggered, m_canvas, &AnnotationCanvas::undo);
    m_undoAction->setEnabled(false);

    m_redoAction = new QAction(I18n::text("common.redo"), this);
    m_redoAction->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Shift+Z")), QKeySequence(QStringLiteral("Ctrl+Y"))});
    m_actionIcons.append({m_redoAction, OverlayIconKind::Redo});
    connect(m_redoAction, &QAction::triggered, m_canvas, &AnnotationCanvas::redo);
    m_redoAction->setEnabled(false);

    QAction* clearAction = new QAction(I18n::text("common.clearAnnotations"), this);
    m_actionIcons.append({clearAction, OverlayIconKind::Clear});
    connect(clearAction, &QAction::triggered, this, [this]() {
        if (!m_canvas->hasAnnotations()) {
            return;
        }
        const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
            this, QMessageBox::Question, I18n::text("common.clearAnnotations"),
            I18n::text("editor.clearQuestion"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes) {
            m_canvas->clearAnnotations();
        }
    });

    m_fitAction = new QAction(I18n::text("editor.fitToWindow"), this);
    m_fitAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+0")));
    connect(m_fitAction, &QAction::triggered, m_canvas, &AnnotationCanvas::fitToView);

    m_zoomInAction = new QAction(I18n::text("editor.zoomIn"), this);
    m_zoomInAction->setShortcuts(QKeySequence::keyBindings(QKeySequence::ZoomIn));
    connect(m_zoomInAction, &QAction::triggered, m_canvas, &AnnotationCanvas::zoomIn);

    m_zoomOutAction = new QAction(I18n::text("editor.zoomOut"), this);
    m_zoomOutAction->setShortcuts(QKeySequence::keyBindings(QKeySequence::ZoomOut));
    connect(m_zoomOutAction, &QAction::triggered, m_canvas, &AnnotationCanvas::zoomOut);

    QAction* closeAction = new QAction(I18n::text("common.close"), this);
    closeAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+W")));
    connect(closeAction, &QAction::triggered, this, &QWidget::close);

    m_menuBar = new QMenuBar(this);
    m_menuBar->setObjectName(QStringLiteral("editorMenuBar"));
    m_menuBar->setNativeMenuBar(false);

    QMenu* fileMenu = m_menuBar->addMenu(I18n::text("editor.fileMenu"));
    fileMenu->setProperty("editorMenu", true);
    fileMenu->addAction(m_saveAction);
    fileMenu->addAction(m_saveAsAction);
    fileMenu->addAction(m_copyAction);
    fileMenu->addSeparator();
    fileMenu->addAction(closeAction);

    QMenu* editMenu = m_menuBar->addMenu(I18n::text("editor.editMenu"));
    editMenu->setProperty("editorMenu", true);
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    editMenu->addAction(clearAction);

    QMenu* viewMenu = m_menuBar->addMenu(I18n::text("editor.viewMenu"));
    viewMenu->setProperty("editorMenu", true);
    viewMenu->addAction(m_fitAction);
    viewMenu->addAction(m_zoomInAction);
    viewMenu->addAction(m_zoomOutAction);

    QMenu* toolsMenu = m_menuBar->addMenu(I18n::text("editor.toolsMenu"));
    toolsMenu->setProperty("editorMenu", true);
    auto* toolGroup = new QActionGroup(this);
    toolGroup->setExclusive(true);

    const struct ToolDefinition {
        AnnotationTool tool;
        QString label;
        QString shortcut;
        QString hint;
    } definitions[] = {
        {AnnotationTool::Pen, I18n::text("tool.name.pen"), QStringLiteral("P"),
         I18n::text("hint.penFree")},
        {AnnotationTool::Highlighter, I18n::text("tool.name.highlighter"), QStringLiteral("H"),
         I18n::text("hint.highlighterFree")},
        {AnnotationTool::Line, I18n::text("tool.name.line"), QStringLiteral("L"),
         I18n::text("hint.line")},
        {AnnotationTool::Arrow, I18n::text("tool.name.arrow"), QStringLiteral("A"),
         I18n::text("hint.arrow")},
        {AnnotationTool::Rectangle, I18n::text("tool.name.rectangle"), QStringLiteral("R"),
         I18n::text("hint.rectangle")},
        {AnnotationTool::Ellipse, I18n::text("tool.name.ellipse"), QStringLiteral("E"),
         I18n::text("hint.ellipse")},
        {AnnotationTool::Text, I18n::text("tool.name.text"), QStringLiteral("T"),
         I18n::text("hint.textClick")},
        {AnnotationTool::Marker, I18n::text("tool.name.marker"), QStringLiteral("M"),
         I18n::text("hint.markerClick")},
        {AnnotationTool::Pixelate, I18n::text("tool.name.pixelate"), QStringLiteral("X"),
         I18n::text("hint.pixelateFree")},
        {AnnotationTool::Blur, I18n::text("tool.name.blur"), QStringLiteral("B"),
         I18n::text("hint.blurFree")},
        {AnnotationTool::Crop, I18n::text("tool.name.crop"), QStringLiteral("C"),
         I18n::text("editor.cropPrompt")},
    };

    for (const ToolDefinition& definition : definitions) {
        auto* action = new QAction(definition.label, this);
        action->setCheckable(true);
        action->setData(static_cast<int>(definition.tool));
        action->setShortcut(QKeySequence(definition.shortcut));
        action->setToolTip(QStringLiteral("%1 (%2) — %3").arg(definition.label, definition.shortcut, definition.hint));
        action->setShortcutContext(Qt::WindowShortcut);
        action->setProperty("hint", definition.hint);
        if (definition.tool == m_canvas->tool()) {
            action->setChecked(true);
        }
        if (definition.tool == AnnotationTool::Pen) {
            m_penToolAction = action;
        }
        if (definition.tool == AnnotationTool::Crop) {
            m_cropToolAction = action;
        }
        m_actionIcons.append({action, iconForTool(definition.tool)});
        toolGroup->addAction(action);
        toolsMenu->addAction(action);
    }

    connect(toolGroup, &QActionGroup::triggered, this, [this](QAction* action) {
        const AnnotationTool tool = static_cast<AnnotationTool>(action->data().toInt());
        m_canvas->setTool(tool);
        updateCursorHint();
    });

    connect(m_canvas, &AnnotationCanvas::cropRequested, this, [this](const QRect& rectangle) {
        const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
            this, QMessageBox::Question, I18n::text("editor.cropTitle"),
            I18n::text("editor.cropConfirm").arg(rectangle.width()).arg(rectangle.height()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer != QMessageBox::Yes) {
            return;
        }
        m_canvas->cropToRectangle(rectangle);
        if (m_penToolAction != nullptr) {
            m_penToolAction->setChecked(true);
        }
        m_canvas->setTool(AnnotationTool::Pen);
        updateCursorHint();
    });

    QMenu* helpMenu = m_menuBar->addMenu(I18n::text("editor.helpMenu"));
    helpMenu->setProperty("editorMenu", true);
    QAction* shortcutsAction = new QAction(I18n::text("nav.shortcuts"), this);
    connect(shortcutsAction, &QAction::triggered, this, [this]() {
        SettingsTheme::showPlainMessage(
            this, QMessageBox::Information, I18n::text("editor.shortcutsTitle"),
            I18n::text("editor.shortcutsHelp"));
    });
    helpMenu->addAction(shortcutsAction);
}

void EditorWindow::createInterface()
{
    auto* headerChrome = new QWidget(this);
    headerChrome->setObjectName(QStringLiteral("editorHeaderChrome"));
    headerChrome->setAttribute(Qt::WA_StyledBackground, true);
    auto* headerLayout = new QVBoxLayout(headerChrome);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(0);

    m_titleBar = new SettingsTitleBar(I18n::text("editor.titleEditor"), headerChrome);
    connect(m_titleBar, &SettingsTitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &SettingsTitleBar::maximizeToggleRequested, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    connect(m_titleBar, &SettingsTitleBar::closeRequested, this, &QWidget::close);
    headerLayout->addWidget(m_titleBar);
    headerLayout->addWidget(m_menuBar);
    setMenuWidget(headerChrome);

    QToolBar* toolsBar = addToolBar(I18n::text("editor.toolsMenu"));
    toolsBar->setObjectName(QStringLiteral("toolsToolBar"));
    toolsBar->setMovable(false);
    toolsBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolsBar->setIconSize(QSize(18, 18));

    for (QAction* action : m_menuBar->actions()) {
        if (action->menu() != nullptr && action->menu()->title() == I18n::text("editor.toolsMenu")) {
            toolsBar->addActions(action->menu()->actions());
            break;
        }
    }

    toolsBar->addSeparator();
    auto* colorLabel = new QLabel(I18n::text("colorLabelPlain"), this);
    colorLabel->setObjectName(QStringLiteral("editorToolbarLabel"));
    toolsBar->addWidget(colorLabel);

    m_colorButton = new QToolButton(this);
    m_colorButton->setAutoRaise(true);
    m_colorButton->setCursor(Qt::PointingHandCursor);
    m_colorButton->setToolTip(I18n::text("editor.annotationColor"));
    auto* picker = new ColorPickerPopover(this);
    connect(picker, &ColorPickerPopover::colorChanged, this, [this](const QColor& selected) {
        if (!selected.isValid()) return;
        m_canvas->setColor(selected);
        updateColorButton();
    });
    connect(picker, &ColorPickerPopover::closeRequested, this, [picker]() { picker->hide(); });
    connect(m_colorButton, &QToolButton::clicked, this, [this, picker]() {
        if (picker->isVisible()) {
            picker->hide();
            return;
        }
        picker->setColor(m_canvas->color());
        picker->adjustSize();
        QRect avail = screen()->availableGeometry();
        QPoint globalPos = m_colorButton->mapToGlobal(QPoint(0, -picker->height() - 8));
        int x = globalPos.x();
        if (x + picker->width() > avail.right() - 8) x = avail.right() - picker->width() - 8;
        x = std::max(x, avail.left() + 8);
        int y = globalPos.y();
        if (y < avail.top() + 8) y = m_colorButton->mapToGlobal(QPoint(0, m_colorButton->height() + 8)).y();
        picker->move(x, y);
        picker->show();
        picker->raise();
    });
    toolsBar->addWidget(m_colorButton);

    auto* widthLabel = new QLabel(I18n::text("widthLabelPlain"), this);
    widthLabel->setObjectName(QStringLiteral("editorToolbarLabel"));
    toolsBar->addWidget(widthLabel);
    m_widthSpin = new QSpinBox(this);
    m_widthSpin->setObjectName(QStringLiteral("editorWidthSpin"));
    m_widthSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_widthSpin->setAlignment(Qt::AlignCenter);
    m_widthSpin->setRange(1, 40);
    m_widthSpin->setSuffix(QStringLiteral(" px"));
    m_widthSpin->setValue(m_canvas->strokeWidth());
    m_widthSpin->setFixedWidth(64);
    m_widthSpin->setToolTip(I18n::text("editor.thicknessAccessible"));
    connect(m_widthSpin, qOverload<int>(&QSpinBox::valueChanged), m_canvas, &AnnotationCanvas::setStrokeWidth);
    toolsBar->addWidget(m_widthSpin);

    m_fillShapesCheck = new ThemedCheckBox(I18n::text("tool.fill"), this);
    m_fillShapesCheck->setObjectName(QStringLiteral("fillShapesCheck"));
    m_fillShapesCheck->setToolTip(I18n::text("tool.fillHint"));
    connect(m_fillShapesCheck, &QCheckBox::toggled, m_canvas, &AnnotationCanvas::setFillShapes);
    toolsBar->addWidget(m_fillShapesCheck);

    addToolBarBreak(Qt::TopToolBarArea);
    QToolBar* actionsBar = addToolBar(I18n::text("menu.actions"));
    actionsBar->setObjectName(QStringLiteral("actionsToolBar"));
    actionsBar->setMovable(false);
    actionsBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    actionsBar->setIconSize(QSize(16, 16));
    actionsBar->addAction(m_undoAction);
    actionsBar->addAction(m_redoAction);
    actionsBar->addSeparator();
    actionsBar->addAction(m_fitAction);
    actionsBar->addAction(m_zoomOutAction);
    actionsBar->addAction(m_zoomInAction);
    actionsBar->addSeparator();
    actionsBar->addAction(m_copyAction);

    // Dedicated QToolButton prevents QAction::changed() from overwriting the accentText icon
    // used on the primary toolbar button while preserving normalIconColor in the Arquivo menu.
    m_saveToolButton = new QToolButton(actionsBar);
    m_saveToolButton->setObjectName(QStringLiteral("editorPrimaryActionButton"));
    m_saveToolButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_saveToolButton->setIconSize(QSize(16, 16));
    m_saveToolButton->setCursor(Qt::PointingHandCursor);
    m_saveToolButton->setText(m_saveAction->text());
    m_saveToolButton->setToolTip(m_saveAction->toolTip());
    m_saveToolButton->setEnabled(m_saveAction->isEnabled());
    connect(m_saveToolButton, &QToolButton::clicked, m_saveAction, &QAction::trigger);
    connect(m_saveAction, &QAction::changed, m_saveToolButton, [this]() {
        m_saveToolButton->setText(m_saveAction->text());
        m_saveToolButton->setToolTip(m_saveAction->toolTip());
        m_saveToolButton->setEnabled(m_saveAction->isEnabled());
    });
    QAction* saveWidgetAction = actionsBar->addWidget(m_saveToolButton);
    if (saveWidgetAction != nullptr) {
        saveWidgetAction->setText(m_saveAction->text());
        saveWidgetAction->setToolTip(m_saveAction->toolTip());
        connect(m_saveAction, &QAction::changed, m_saveToolButton, [this, saveWidgetAction]() {
            saveWidgetAction->setText(m_saveAction->text());
            saveWidgetAction->setToolTip(m_saveAction->toolTip());
            saveWidgetAction->setEnabled(m_saveAction->isEnabled());
        });
        connect(saveWidgetAction, &QAction::triggered, m_saveAction, &QAction::trigger);
    }
    actionsBar->addAction(m_saveAsAction);

    // Botão de crop visível na barra de ações também
    if (m_cropToolAction != nullptr) {
        toolsBar->addSeparator();
        toolsBar->addAction(m_cropToolAction);
    }

    // Painel direito: correção de cor + presets estéticos (CleanShot style)
    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("editorCentralSplitter"));
    splitter->setChildrenCollapsible(false);
    // Reparent m_canvas safely: reparent to splitter BEFORE setCentralWidget, so QMainWindow does not delete it.
    m_canvas->setParent(splitter);
    splitter->addWidget(m_canvas);
    QWidget* stylingPanel = createStylingPanel();
    stylingPanel->setParent(splitter);
    splitter->addWidget(stylingPanel);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    splitter->setSizes({820, 300});
    splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: rgba(120,130,150,60); width: 1px; }"));
    setCentralWidget(splitter);

    m_cleanColorSourceImage = m_canvas->image();
    rebuildAestheticCombo();
    updateStylePreviewLabel();

    statusBar()->setObjectName(QStringLiteral("editorStatusBar"));
    statusBar()->setSizeGripEnabled(true);
    m_hintLabel = new QLabel(this);
    m_hintLabel->setObjectName(QStringLiteral("editorStatusLabel"));
    statusBar()->addWidget(m_hintLabel, 1);
    m_zoomLabel = new QLabel(this);
    m_zoomLabel->setObjectName(QStringLiteral("editorStatusLabel"));
    statusBar()->addPermanentWidget(m_zoomLabel);
}

void EditorWindow::applyTheme(const QString& themeSetting)
{
    m_colors = SettingsTheme::colorsForTheme(SettingsTheme::resolveIsLight(themeSetting));
    setStyleSheet(SettingsTheme::buildEditorStyleSheet(m_colors));
    if (m_titleBar != nullptr) {
        m_titleBar->setThemeColors(m_colors);
    }
    if (m_canvas != nullptr) {
        const QColor backdrop = m_colors.isLight
            ? QColor(QStringLiteral("#edf0f5"))
            : QColor(QStringLiteral("#1b1d23"));
        m_canvas->setBackdropColors(backdrop, QColor(m_colors.borderStrong));
    }
    if (auto* themedFill = qobject_cast<ThemedCheckBox*>(m_fillShapesCheck)) {
        themedFill->setThemeColors(m_colors);
    }
    refreshActionIcons();
    updateColorButton();
}

void EditorWindow::refreshActionIcons()
{
    const QColor normalIconColor(m_colors.textSecondary);
    for (const auto& pair : m_actionIcons) {
        pair.first->setIcon(makeVectorActionIcon(pair.second, normalIconColor));
    }
    if (m_saveToolButton != nullptr) {
        m_saveToolButton->setIcon(makeVectorActionIcon(OverlayIconKind::Save, QColor(m_colors.accentText)));
        if (auto* actionsBar = findChild<QToolBar*>(QStringLiteral("actionsToolBar"))) {
            for (QAction* action : actionsBar->actions()) {
                if (actionsBar->widgetForAction(action) == m_saveToolButton) {
                    action->setIcon(makeVectorActionIcon(OverlayIconKind::Save, normalIconColor));
                    break;
                }
            }
        }
    }
}

void EditorWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_titleBar != nullptr) {
        m_titleBar->setMaximizedState(isMaximized());
    } else if (event->type() == QEvent::ApplicationPaletteChange
               && m_settings.theme == QStringLiteral("system")) {
        applyTheme(QStringLiteral("system"));
    }
}

void EditorWindow::updateTitle()
{
    const QString name = m_currentPath.isEmpty()
        ? I18n::text("editor.titleUnsaved")
        : QFileInfo(m_currentPath).fileName();
    setWindowTitle(I18n::text("msg.windowTitleAlt").arg(name));
    setWindowModified(m_dirty);
    if (m_titleBar != nullptr) {
        m_titleBar->setTitle(m_dirty
                                 ? I18n::text("msg.windowTitleDirty").arg(name)
                                 : I18n::text("msg.windowTitleFile").arg(name));
    }
}

void EditorWindow::updateActions()
{
    m_undoAction->setEnabled(m_canvas->canUndo());
    m_redoAction->setEnabled(m_canvas->canRedo());
}

void EditorWindow::updateColorButton()
{
    QPixmap swatch(36, 36);
    swatch.fill(Qt::transparent);
    QPainter painter(&swatch);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(m_colors.borderStrong), 2.0));
    painter.setBrush(m_canvas->color());
    painter.drawRoundedRect(QRectF(2, 2, 32, 32), 6, 6);
    painter.end();
    swatch.setDevicePixelRatio(2.0);
    m_colorButton->setIcon(QIcon(swatch));
    m_colorButton->setIconSize(QSize(18, 18));
}

void EditorWindow::updateCursorHint()
{
    QString hint = I18n::text("hint.dragDrawSaveAs");
    switch (m_canvas->tool()) {
    case AnnotationTool::Select:
        hint = I18n::text("hint.select");
        break;
    case AnnotationTool::Pen:
        hint = I18n::text("hint.pen");
        break;
    case AnnotationTool::Highlighter:
        hint = I18n::text("hint.highlighter");
        break;
    case AnnotationTool::Line:
    case AnnotationTool::Arrow:
        hint = I18n::text("hint.shapeFree");
        break;
    case AnnotationTool::Rectangle:
    case AnnotationTool::Ellipse:
        hint = I18n::text("hint.shape");
        break;
    case AnnotationTool::Text:
        hint = I18n::text("hint.text");
        break;
    case AnnotationTool::Marker:
        hint = I18n::text("hint.marker");
        break;
    case AnnotationTool::Pixelate:
        hint = I18n::text("hint.pixelate");
        break;
    case AnnotationTool::Blur:
        hint = I18n::text("hint.blur");
        break;
    case AnnotationTool::Crop:
        hint = I18n::text("hint.crop");
        break;
    }
    m_hintLabel->setText(hint);
}

bool EditorWindow::saveRequested(bool saveAs)
{
    QString path;
    if (saveAs || m_currentPath.isEmpty()) {
        path = chooseSavePath();
        if (path.isEmpty()) {
            return false;
        }
    } else {
        path = m_currentPath;
    }

    QString error;
    if (!saveToPath(path, &error)) {
        SettingsTheme::showPlainMessage(this, QMessageBox::Critical, I18n::text("common.save"), error);
        return false;
    }
    return true;
}

QString EditorWindow::chooseSavePath()
{
    const QString defaultPath = m_currentPath.isEmpty() ? suggestedPath() : m_currentPath;
    QString preferredFormat = m_settings.imageFormat;
    if (!m_currentPath.isEmpty()) {
        const QString suffixFormat = FileNaming::imageFormatFromExtension(QFileInfo(m_currentPath).suffix());
        if (!suffixFormat.isEmpty()) {
            preferredFormat = suffixFormat;
        }
    }
    return SaveFileDialog::chooseSaveImagePath(this, defaultPath, preferredFormat);
}

QString EditorWindow::suggestedPath() const
{
    return FileNaming::suggestedFilePath(m_settings.saveDirectory, m_settings.fileNamePattern,
                                         m_settings.imageFormat);
}

bool EditorWindow::saveToPath(const QString& requestedPath, QString* errorMessage)
{
    const QImage flattened = m_canvas->flattenedImage();
    QString savedPath;
    if (!ImageFileWriter::saveImage(flattened, requestedPath, m_settings, &savedPath, errorMessage)) {
        return false;
    }

    m_currentPath = savedPath;
    m_dirty = false;
    updateTitle();

    QString clipboardError;
    if (m_settings.copyAfterCapture && !DesktopIntegration::copyImageToClipboard(flattened, &clipboardError)) {
        statusBar()->showMessage(I18n::text("capture.savedCopyIssue").arg(savedPath, clipboardError), 7000);
    } else if (m_settings.copyAfterCapture) {
        statusBar()->showMessage(I18n::text("capture.savedAndCopied").arg(savedPath), 6000);
    } else {
        statusBar()->showMessage(I18n::text("capture.savedIn").arg(savedPath), 5000);
    }
    return true;
}


namespace {

QString colorPresetsFilePath(const QString& configDir)
{
    return QDir(configDir).filePath(QStringLiteral("color-presets.json"));
}

QVector<QPair<QString, ColorAdjustment>> loadColorPresets(const QString& configDir)
{
    QVector<QPair<QString, ColorAdjustment>> result;
    QFile file(colorPresetsFilePath(configDir));
    if (!file.open(QIODevice::ReadOnly)) return result;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) return result;
    for (const QJsonValue& item : doc.array()) {
        const QJsonObject obj = item.toObject();
        result.append({obj.value(QStringLiteral("name")).toString(), ColorAdjustment::fromJson(obj)});
    }
    return result;
}

bool saveColorPresets(const QVector<QPair<QString, ColorAdjustment>>& presets, const QString& configDir)
{
    QDir().mkpath(configDir);
    QJsonArray arr;
    for (const auto& pair : presets) {
        QJsonObject obj = pair.second.toJson();
        obj.insert(QStringLiteral("name"), pair.first);
        arr.append(obj);
    }
    QSaveFile file(colorPresetsFilePath(configDir));
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(arr).toJson());
    return file.commit();
}

QSlider* makePanelSlider(QWidget* parent, int minVal, int maxVal, int initial, const QString& objectName)
{
    auto* slider = new QSlider(Qt::Horizontal, parent);
    slider->setObjectName(objectName);
    slider->setRange(minVal, maxVal);
    slider->setValue(initial);
    slider->setSingleStep(5);
    slider->setPageStep(10);
    slider->setFixedHeight(22);
    return slider;
}

} // namespace

QWidget* EditorWindow::createStylingPanel()
{
    m_colorCommitTimer = new QTimer(this);
    m_colorCommitTimer->setSingleShot(true);
    m_colorCommitTimer->setInterval(180);
    connect(m_colorCommitTimer, &QTimer::timeout, this, &EditorWindow::commitColorAdjustment);

    auto* panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("stylingSidePanel"));
    panel->setMinimumWidth(272);
    panel->setMaximumWidth(340);
    auto* outer = new QVBoxLayout(panel);
    outer->setContentsMargins(12, 10, 12, 10);
    outer->setSpacing(8);

    const QString labelStyle = QStringLiteral("font-size: 12px; font-weight: 600; background: transparent;");

    // --- Estética pronta para compartilhar ---
    auto* styleHeading = new QLabel(I18n::text("style.preset"), panel);
    styleHeading->setStyleSheet(labelStyle);
    outer->addWidget(styleHeading);

    m_aestheticCombo = new QComboBox(panel);
    m_aestheticCombo->setObjectName(QStringLiteral("aestheticPresetCombo"));
    m_aestheticCombo->setMinimumHeight(30);
    outer->addWidget(m_aestheticCombo);

    auto* aestheticButtons = new QHBoxLayout();
    auto* applyStyleBtn = new QPushButton(I18n::text("style.apply"), panel);
    applyStyleBtn->setObjectName(QStringLiteral("applyAestheticButton"));
    applyStyleBtn->setProperty("buttonRole", QStringLiteral("secondary"));
    applyStyleBtn->setCursor(Qt::PointingHandCursor);
    connect(applyStyleBtn, &QPushButton::clicked, this, &EditorWindow::applySelectedAesthetic);
    aestheticButtons->addWidget(applyStyleBtn, 1);
    auto* saveStylePresetBtn = new QPushButton(I18n::text("style.savePreset"), panel);
    saveStylePresetBtn->setObjectName(QStringLiteral("saveAestheticPresetButton"));
    saveStylePresetBtn->setProperty("buttonRole", QStringLiteral("secondary"));
    saveStylePresetBtn->setCursor(Qt::PointingHandCursor);
    connect(saveStylePresetBtn, &QPushButton::clicked, this, [this]() {
        const QString name = QInputDialog::getText(this, I18n::text("style.newPreset"),
                                                   I18n::text("style.presetNamePrompt"));
        if (name.trimmed().isEmpty()) return;
        AestheticPreset custom = AestheticPreset::fromJson(m_aestheticCombo->currentData().toJsonObject());
        custom.id = QStringLiteral("custom-") + QString::number(QDateTime::currentMSecsSinceEpoch());
        custom.name = name.trimmed();
        QVector<AestheticPreset> list = AestheticRenderer::loadUserPresets(SettingsRepository().configurationDirectory());
        list.append(custom);
        if (AestheticRenderer::saveUserPresets(list, SettingsRepository().configurationDirectory())) {
            rebuildAestheticCombo(custom.id);
        }
    });
    aestheticButtons->addWidget(saveStylePresetBtn, 1);
    outer->addLayout(aestheticButtons);

    m_stylePreviewLabel = new QLabel(panel);
    m_stylePreviewLabel->setObjectName(QStringLiteral("stylePreviewHint"));
    m_stylePreviewLabel->setWordWrap(true);
    outer->addWidget(m_stylePreviewLabel);

    // --- Correção de cor ---
    auto* colorHeading = new QLabel(I18n::text("style.colorSection"), panel);
    colorHeading->setStyleSheet(labelStyle + QStringLiteral(" margin-top: 6px;"));
    outer->addWidget(colorHeading);

    m_colorPresetCombo = new QComboBox(panel);
    m_colorPresetCombo->setObjectName(QStringLiteral("colorAdjustmentPresetCombo"));
    m_colorPresetCombo->addItem(QStringLiteral("—"), ColorAdjustment().toJson());
    for (const auto& pair : loadColorPresets(m_settings.saveDirectory.isEmpty() ? QDir::homePath() + QStringLiteral("/.config/screenqueen") : QDir::homePath() + QStringLiteral("/.config/screenqueen"))) {
        m_colorPresetCombo->addItem(pair.first, pair.second.toJson());
    }
    // Reload presets from SettingsRepository config dir
    SettingsRepository repo;
    m_colorPresetCombo->clear();
    m_colorPresetCombo->addItem(QStringLiteral("—"), ColorAdjustment().toJson());
    for (const auto& pair : loadColorPresets(repo.configurationDirectory())) {
        m_colorPresetCombo->addItem(pair.first, pair.second.toJson());
    }
    m_colorPresetCombo->setMinimumHeight(28);
    connect(m_colorPresetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index <= 0 || m_stylingUpdating) return;
        applySavedColorPreset(index);
    });
    outer->addWidget(m_colorPresetCombo);

    struct SliderSpec {
        const char* labelKey;
        QSlider** outSlider;
        QLabel** outLabel;
        int minV;
        int maxV;
        const char* objName;
    };
    SliderSpec specs[] = {
        {"style.exposure", &m_exposureSlider, &m_exposureValue, -100, 100, "exposureSlider"},
        {"style.contrast", &m_contrastSlider, &m_contrastValue, -100, 100, "contrastSlider"},
        {"style.saturation", &m_saturationSlider, &m_saturationValue, -100, 100, "saturationSlider"},
        {"style.sharpness", &m_sharpnessSlider, &m_sharpnessValue, 0, 100, "sharpnessSlider"},
        {"style.temperature", &m_temperatureSlider, &m_temperatureValue, -100, 100, "temperatureSlider"},
    };
    for (const SliderSpec& spec : specs) {
        auto* row = new QHBoxLayout();
        auto* lbl = new QLabel(I18n::text(spec.labelKey), panel);
        auto* val = new QLabel(QStringLiteral("0"), panel);
        val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        val->setMinimumWidth(30);
        row->addWidget(lbl, 1);
        row->addWidget(val);
        outer->addLayout(row);
        QSlider* slider = makePanelSlider(panel, spec.minV, spec.maxV, 0, QString::fromLatin1(spec.objName));
        *spec.outSlider = slider;
        *spec.outLabel = val;
        connect(slider, &QSlider::valueChanged, this, [this]() {
            applyColorAdjustmentsLive();
            if (!m_stylingUpdating) {
                previewColorAdjustment();
                if (m_colorCommitTimer != nullptr) {
                    m_colorCommitTimer->start();
                }
            }
        });
        connect(slider, &QSlider::sliderReleased, this, &EditorWindow::commitColorAdjustment);
        connect(slider, &QSlider::sliderPressed, this, [this]() { m_previewStartAdjustment = m_committedColorAdjustment; });
        outer->addWidget(slider);
    }

    auto* colorButtonsRow = new QHBoxLayout();
    auto* resetBtn = new QPushButton(I18n::text("style.resetColor"), panel);
    resetBtn->setObjectName(QStringLiteral("resetColorButton"));
    resetBtn->setProperty("buttonRole", QStringLiteral("ghost"));
    resetBtn->setCursor(Qt::PointingHandCursor);
    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        m_stylingUpdating = true;
        for (QSlider* s : {m_exposureSlider, m_contrastSlider, m_saturationSlider, m_sharpnessSlider, m_temperatureSlider}) {
            if (s != nullptr) s->setValue(0);
        }
        m_stylingUpdating = false;
        applyColorAdjustmentsLive();
        commitColorAdjustment();
    });
    auto* saveColorBtn = new QPushButton(I18n::text("style.savePreset"), panel);
    saveColorBtn->setObjectName(QStringLiteral("saveColorPresetButton"));
    saveColorBtn->setProperty("buttonRole", QStringLiteral("secondary"));
    saveColorBtn->setCursor(Qt::PointingHandCursor);
    connect(saveColorBtn, &QPushButton::clicked, this, &EditorWindow::saveColorPreset);
    colorButtonsRow->addWidget(resetBtn);
    colorButtonsRow->addWidget(saveColorBtn);
    outer->addLayout(colorButtonsRow);

    outer->addStretch(1);
    return panel;
}

void EditorWindow::applyColorAdjustmentsLive()
{
    if (m_stylingUpdating || m_exposureSlider == nullptr) return;
    m_exposureValue->setText(QString::number(m_exposureSlider->value()));
    m_contrastValue->setText(QString::number(m_contrastSlider->value()));
    m_saturationValue->setText(QString::number(m_saturationSlider->value()));
    m_sharpnessValue->setText(QString::number(m_sharpnessSlider->value()));
    m_temperatureValue->setText(QString::number(m_temperatureSlider->value()));
}

void EditorWindow::previewColorAdjustment()
{
    if (m_exposureSlider == nullptr) return;
    const ColorAdjustment target{
        m_exposureSlider->value() / 100.0,
        m_contrastSlider->value() / 100.0,
        m_saturationSlider->value() / 100.0,
        m_sharpnessSlider->value() / 100.0,
        m_temperatureSlider->value(),
    };
    if (m_cleanColorSourceImage.isNull()) {
        m_cleanColorSourceImage = m_canvas->image();
    }
    m_canvas->setPreviewImage(applyColorAdjustment(m_cleanColorSourceImage, target));
}

void EditorWindow::commitColorAdjustment()
{
    if (m_exposureSlider == nullptr) return;
    previewColorAdjustment();
    m_committedColorAdjustment = ColorAdjustment{
        m_exposureSlider->value() / 100.0,
        m_contrastSlider->value() / 100.0,
        m_saturationSlider->value() / 100.0,
        m_sharpnessSlider->value() / 100.0,
        m_temperatureSlider->value(),
    };
    m_canvas->commitPreviewImage(m_canvas->image());
    m_dirty = true;
    updateTitle();
    updateActions();
}

void EditorWindow::rebuildAestheticCombo(const QString& selectedId)
{
    if (m_aestheticCombo == nullptr) return;
    const QString current = selectedId.isEmpty() ? m_aestheticCombo->currentData().toString() : selectedId;
    m_aestheticCombo->blockSignals(true);
    m_aestheticCombo->clear();
    const QVector<AestheticPreset> builtins = AestheticRenderer::builtInPresets();
    for (const AestheticPreset& p : builtins) {
        m_aestheticCombo->addItem(p.name, p.toJson());
    }
    const QVector<AestheticPreset> custom = AestheticRenderer::loadUserPresets(SettingsRepository().configurationDirectory());
    for (const AestheticPreset& p : custom) {
        m_aestheticCombo->addItem(QStringLiteral("★ ") + p.name, p.toJson());
    }
    const int idx = m_aestheticCombo->findData(current);
    if (!selectedId.isEmpty()) {
        for (int i = 0; i < m_aestheticCombo->count(); ++i) {
            if (AestheticPreset::fromJson(m_aestheticCombo->itemData(i).toJsonObject()).id == selectedId) {
                m_aestheticCombo->setCurrentIndex(i);
                break;
            }
        }
    } else if (idx >= 0) {
        m_aestheticCombo->setCurrentIndex(idx);
    }
    m_aestheticCombo->blockSignals(false);
}

void EditorWindow::applySelectedAesthetic()
{
    if (m_aestheticCombo == nullptr || m_canvas->image().isNull()) return;
    const AestheticPreset preset = AestheticPreset::fromJson(m_aestheticCombo->currentData().toJsonObject());
    if (m_aestheticCombo->currentData().toJsonObject().value(QStringLiteral("id")).toString() == QStringLiteral("none")) { m_activeAesthetic = preset; return; }
    m_activeAesthetic = preset;
    m_canvas->applyImageAdjustment([&](const QImage& src) {
        return AestheticRenderer::applyPreset(src, preset);
    });
    m_dirty = true;
    updateTitle();
    updateActions();
    updateStylePreviewLabel();
}

void EditorWindow::saveCurrentAsPreset()
{
}

void EditorWindow::updateStylePreviewLabel()
{
    if (m_stylePreviewLabel != nullptr && m_aestheticCombo != nullptr) {
        const AestheticPreset p = AestheticPreset::fromJson(m_aestheticCombo->currentData().toJsonObject());
        m_stylePreviewLabel->setText(QStringLiteral("%1 · %2 px · r%3").arg(p.id == QStringLiteral("none") ? I18n::text("capture.saveDirect") : p.name).arg(p.padding).arg(p.cornerRadius));
    }
}

void EditorWindow::saveColorPreset()
{
    const QString name = QStringLiteral("Preset %1").arg(m_colorPresetCombo->count());
    ColorAdjustment adj{
        m_exposureSlider->value() / 100.0,
        m_contrastSlider->value() / 100.0,
        m_saturationSlider->value() / 100.0,
        m_sharpnessSlider->value() / 100.0,
        m_temperatureSlider->value(),
    };
    QVector<QPair<QString, ColorAdjustment>> presets = loadColorPresets(SettingsRepository().configurationDirectory());
    presets.append({name, adj});
    if (saveColorPresets(presets, SettingsRepository().configurationDirectory())) {
        m_colorPresetCombo->addItem(name, adj.toJson());
        statusBar()->showMessage(QStringLiteral("%1: %2").arg(I18n::text("style.savePreset"), name), 3000);
    }
}

void EditorWindow::applySavedColorPreset(int index)
{
    if (index <= 0 || m_colorPresetCombo == nullptr) return;
    const ColorAdjustment adj = ColorAdjustment::fromJson(m_colorPresetCombo->itemData(index).toJsonObject());
    m_stylingUpdating = true;
    m_exposureSlider->setValue(qRound(adj.exposure * 100));
    m_contrastSlider->setValue(qRound(adj.contrast * 100));
    m_saturationSlider->setValue(qRound(adj.saturation * 100));
    m_sharpnessSlider->setValue(qRound(adj.sharpness * 100));
    m_temperatureSlider->setValue(adj.temperature);
    m_stylingUpdating = false;
    applyColorAdjustmentsLive();
    m_committedColorAdjustment = ColorAdjustment{999,0,0,0,0}; // force commit even if current values match
    commitColorAdjustment();
}

void EditorWindow::closeEvent(QCloseEvent* event)
{
    if (!m_dirty) {
        event->accept();
        return;
    }

    QMessageBox messageBox(this);
    messageBox.setWindowTitle(I18n::text("msg.captureUnsavedTitle"));
    messageBox.setIcon(QMessageBox::Question);
    messageBox.setTextFormat(Qt::PlainText);
    messageBox.setText(I18n::text("editor.saveBeforeClose"));
    messageBox.setInformativeText(m_currentPath.isEmpty()
                                      ? I18n::text("editor.unsavedChanges")
                                      : m_currentPath);
    messageBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    messageBox.setDefaultButton(QMessageBox::Save);
    const int answer = messageBox.exec();

    if (answer == QMessageBox::Cancel) {
        event->ignore();
        return;
    }
    if (answer == QMessageBox::Save) {
        if (!saveRequested(false)) {
            event->ignore();
            return;
        }
    }
    if (m_dirty) {
        event->ignore();
        return;
    }
    event->accept();
}
