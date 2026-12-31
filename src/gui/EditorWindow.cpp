#include "gui/EditorWindow.h"

#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "gui/AnnotationCanvas.h"
#include "gui/SaveFileDialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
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
        m_zoomLabel->setText(QStringLiteral("%1 × %2 px · %3")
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

    m_zoomLabel->setText(QStringLiteral("%1 × %2 px · %3")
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
    m_saveAction = new QAction(QStringLiteral("Salvar"), this);
    m_saveAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+S")));
    m_saveAction->setShortcutContext(Qt::WindowShortcut);
    m_saveAction->setToolTip(QStringLiteral("Salvar (Ctrl+S)"));
    m_actionIcons.append({m_saveAction, OverlayIconKind::Save});
    connect(m_saveAction, &QAction::triggered, this, [this]() { saveRequested(false); });

    m_saveAsAction = new QAction(QStringLiteral("Salvar como"), this);
    m_saveAsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    m_saveAsAction->setShortcutContext(Qt::WindowShortcut);
    m_saveAsAction->setToolTip(QStringLiteral("Salvar como (Ctrl+Shift+S)"));
    connect(m_saveAsAction, &QAction::triggered, this, [this]() { saveRequested(true); });

    m_copyAction = new QAction(QStringLiteral("Copiar"), this);
    m_copyAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+C")));
    m_actionIcons.append({m_copyAction, OverlayIconKind::Copy});
    connect(m_copyAction, &QAction::triggered, this, [this]() {
        QString error;
        if (!DesktopIntegration::copyImageToClipboard(m_canvas->flattenedImage(), &error)) {
            SettingsTheme::showPlainMessage(this, QMessageBox::Warning, QStringLiteral("Copiar"), error);
            return;
        }
        statusBar()->showMessage(QStringLiteral("Imagem copiada para a área de transferência."), 3000);
    });

    m_undoAction = new QAction(QStringLiteral("Desfazer"), this);
    m_undoAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Z")));
    m_actionIcons.append({m_undoAction, OverlayIconKind::Undo});
    connect(m_undoAction, &QAction::triggered, m_canvas, &AnnotationCanvas::undo);
    m_undoAction->setEnabled(false);

    m_redoAction = new QAction(QStringLiteral("Refazer"), this);
    m_redoAction->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Shift+Z")), QKeySequence(QStringLiteral("Ctrl+Y"))});
    m_actionIcons.append({m_redoAction, OverlayIconKind::Redo});
    connect(m_redoAction, &QAction::triggered, m_canvas, &AnnotationCanvas::redo);
    m_redoAction->setEnabled(false);

    QAction* clearAction = new QAction(QStringLiteral("Limpar anotações"), this);
    m_actionIcons.append({clearAction, OverlayIconKind::Clear});
    connect(clearAction, &QAction::triggered, this, [this]() {
        if (!m_canvas->hasAnnotations()) {
            return;
        }
        const QMessageBox::StandardButton answer = SettingsTheme::showPlainMessage(
            this, QMessageBox::Question, QStringLiteral("Limpar anotações"),
            QStringLiteral("Remover todas as anotações desta imagem?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes) {
            m_canvas->clearAnnotations();
        }
    });

    m_fitAction = new QAction(QStringLiteral("Ajustar à janela"), this);
    m_fitAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+0")));
    connect(m_fitAction, &QAction::triggered, m_canvas, &AnnotationCanvas::fitToView);

    m_zoomInAction = new QAction(QStringLiteral("Aproximar"), this);
    m_zoomInAction->setShortcuts(QKeySequence::keyBindings(QKeySequence::ZoomIn));
    connect(m_zoomInAction, &QAction::triggered, m_canvas, &AnnotationCanvas::zoomIn);

    m_zoomOutAction = new QAction(QStringLiteral("Afastar"), this);
    m_zoomOutAction->setShortcuts(QKeySequence::keyBindings(QKeySequence::ZoomOut));
    connect(m_zoomOutAction, &QAction::triggered, m_canvas, &AnnotationCanvas::zoomOut);

    QAction* closeAction = new QAction(QStringLiteral("Fechar"), this);
    closeAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+W")));
    connect(closeAction, &QAction::triggered, this, &QWidget::close);

    m_menuBar = new QMenuBar(this);
    m_menuBar->setObjectName(QStringLiteral("editorMenuBar"));
    m_menuBar->setNativeMenuBar(false);

    QMenu* fileMenu = m_menuBar->addMenu(QStringLiteral("Arquivo"));
    fileMenu->setProperty("editorMenu", true);
    fileMenu->addAction(m_saveAction);
    fileMenu->addAction(m_saveAsAction);
    fileMenu->addAction(m_copyAction);
    fileMenu->addSeparator();
    fileMenu->addAction(closeAction);

    QMenu* editMenu = m_menuBar->addMenu(QStringLiteral("Editar"));
    editMenu->setProperty("editorMenu", true);
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    editMenu->addAction(clearAction);

    QMenu* viewMenu = m_menuBar->addMenu(QStringLiteral("Exibir"));
    viewMenu->setProperty("editorMenu", true);
    viewMenu->addAction(m_fitAction);
    viewMenu->addAction(m_zoomInAction);
    viewMenu->addAction(m_zoomOutAction);

    QMenu* toolsMenu = m_menuBar->addMenu(QStringLiteral("Ferramentas"));
    toolsMenu->setProperty("editorMenu", true);
    auto* toolGroup = new QActionGroup(this);
    toolGroup->setExclusive(true);

    const struct ToolDefinition {
        AnnotationTool tool;
        QString label;
        QString shortcut;
        QString hint;
    } definitions[] = {
        {AnnotationTool::Pen, QStringLiteral("Caneta"), QStringLiteral("P"),
         QStringLiteral("Desenhe livremente com o botão esquerdo.")},
        {AnnotationTool::Highlighter, QStringLiteral("Marca-texto"), QStringLiteral("H"),
         QStringLiteral("Arraste para destacar uma área com transparência.")},
        {AnnotationTool::Line, QStringLiteral("Linha"), QStringLiteral("L"),
         QStringLiteral("Arraste para desenhar uma linha.")},
        {AnnotationTool::Arrow, QStringLiteral("Seta"), QStringLiteral("A"),
         QStringLiteral("Arraste para desenhar uma seta.")},
        {AnnotationTool::Rectangle, QStringLiteral("Retângulo"), QStringLiteral("R"),
         QStringLiteral("Arraste para desenhar um retângulo.")},
        {AnnotationTool::Ellipse, QStringLiteral("Elipse"), QStringLiteral("E"),
         QStringLiteral("Arraste para desenhar uma elipse.")},
        {AnnotationTool::Text, QStringLiteral("Texto"), QStringLiteral("T"),
         QStringLiteral("Clique onde deseja inserir um texto.")},
        {AnnotationTool::Marker, QStringLiteral("Marcador"), QStringLiteral("M"),
         QStringLiteral("Clique para criar um marcador numerado.")},
        {AnnotationTool::Pixelate, QStringLiteral("Pixelação"), QStringLiteral("X"),
         QStringLiteral("Arraste sobre uma área para aplicar borrão visual.")},
        {AnnotationTool::Blur, QStringLiteral("Desfoque"), QStringLiteral("B"),
         QStringLiteral("Arraste sobre uma área para desfocar o conteúdo.")},
        {AnnotationTool::Crop, QStringLiteral("Recortar"), QStringLiteral("C"),
         QStringLiteral("Arraste a área que deve permanecer e confirme o recorte.")},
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
            this, QMessageBox::Question, QStringLiteral("Recortar imagem"),
            QStringLiteral("Recortar a imagem para %1 × %2 px?").arg(rectangle.width()).arg(rectangle.height()),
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

    QMenu* helpMenu = m_menuBar->addMenu(QStringLiteral("Ajuda"));
    helpMenu->setProperty("editorMenu", true);
    QAction* shortcutsAction = new QAction(QStringLiteral("Atalhos"), this);
    connect(shortcutsAction, &QAction::triggered, this, [this]() {
        SettingsTheme::showPlainMessage(
            this, QMessageBox::Information, QStringLiteral("Atalhos do ScreenQueen"),
            QStringLiteral(
                "Salvar: Ctrl+S\n"
                "Salvar como: Ctrl+Shift+S\n"
                "Copiar: Ctrl+C\n"
                "Desfazer: Ctrl+Z\n"
                "Refazer: Ctrl+Shift+Z / Ctrl+Y\n"
                "Ajustar à janela: Ctrl+0\n\n"
                "Ferramentas: P, H, L, A, R, E, T, M, X, B (desfoque), C (recortar)"));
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

    m_titleBar = new SettingsTitleBar(QStringLiteral("Editor — ScreenQueen"), headerChrome);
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

    QToolBar* toolsBar = addToolBar(QStringLiteral("Ferramentas"));
    toolsBar->setObjectName(QStringLiteral("toolsToolBar"));
    toolsBar->setMovable(false);
    toolsBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolsBar->setIconSize(QSize(18, 18));

    for (QAction* action : m_menuBar->actions()) {
        if (action->menu() != nullptr && action->menu()->title() == QStringLiteral("Ferramentas")) {
            toolsBar->addActions(action->menu()->actions());
            break;
        }
    }

    toolsBar->addSeparator();
    auto* colorLabel = new QLabel(QStringLiteral(" Cor "), this);
    colorLabel->setObjectName(QStringLiteral("editorToolbarLabel"));
    toolsBar->addWidget(colorLabel);

    m_colorButton = new QToolButton(this);
    m_colorButton->setAutoRaise(true);
    m_colorButton->setCursor(Qt::PointingHandCursor);
    m_colorButton->setToolTip(QStringLiteral("Cor da anotação"));
    connect(m_colorButton, &QToolButton::clicked, this, [this]() {
        const QColor selected = QColorDialog::getColor(
            m_canvas->color(), this, QStringLiteral("Cor da anotação"), QColorDialog::ShowAlphaChannel);
        if (selected.isValid()) {
            m_canvas->setColor(selected);
            updateColorButton();
        }
    });
    toolsBar->addWidget(m_colorButton);

    auto* widthLabel = new QLabel(QStringLiteral("  Espessura "), this);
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
    m_widthSpin->setToolTip(QStringLiteral("Espessura das anotações"));
    connect(m_widthSpin, qOverload<int>(&QSpinBox::valueChanged), m_canvas, &AnnotationCanvas::setStrokeWidth);
    toolsBar->addWidget(m_widthSpin);

    m_fillShapesCheck = new ThemedCheckBox(QStringLiteral("Preencher"), this);
    m_fillShapesCheck->setObjectName(QStringLiteral("fillShapesCheck"));
    m_fillShapesCheck->setToolTip(QStringLiteral("Preencher retângulos e elipses com a cor atual"));
    connect(m_fillShapesCheck, &QCheckBox::toggled, m_canvas, &AnnotationCanvas::setFillShapes);
    toolsBar->addWidget(m_fillShapesCheck);

    addToolBarBreak(Qt::TopToolBarArea);
    QToolBar* actionsBar = addToolBar(QStringLiteral("Ações"));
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
        ? QStringLiteral("Captura sem título")
        : QFileInfo(m_currentPath).fileName();
    setWindowTitle(QStringLiteral("%1[*] — ScreenQueen").arg(name));
    setWindowModified(m_dirty);
    if (m_titleBar != nullptr) {
        m_titleBar->setTitle(m_dirty
                                 ? QStringLiteral("%1 • — ScreenQueen").arg(name)
                                 : QStringLiteral("%1 — ScreenQueen").arg(name));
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
    QString hint = QStringLiteral("Desenhe com o botão esquerdo. Ctrl+Shift+S salva como.");
    switch (m_canvas->tool()) {
    case AnnotationTool::Select:
        hint = QStringLiteral("Selecionar: arraste para ajustar.");
        break;
    case AnnotationTool::Pen:
        hint = QStringLiteral("Caneta: desenhe livremente. Ctrl+Z desfaz. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Highlighter:
        hint = QStringLiteral("Marca-texto: arraste para destacar. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Line:
    case AnnotationTool::Arrow:
        hint = QStringLiteral("Arraste para desenhar. Shift não restringe. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Rectangle:
    case AnnotationTool::Ellipse:
        hint = QStringLiteral("Arraste para desenhar a forma. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Text:
        hint = QStringLiteral("Texto: clique onde deseja escrever. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Marker:
        hint = QStringLiteral("Marcador: clique para numerar pontos. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Pixelate:
        hint = QStringLiteral("Pixelação: arraste sobre a área para aplicar borrão visual. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Blur:
        hint = QStringLiteral("Desfoque: arraste sobre a área que deseja suavizar. Ctrl+Shift+S salva como.");
        break;
    case AnnotationTool::Crop:
        hint = QStringLiteral("Recortar: arraste a área que deve permanecer e confirme o recorte.");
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
        SettingsTheme::showPlainMessage(this, QMessageBox::Critical, QStringLiteral("Salvar"), error);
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
        statusBar()->showMessage(QStringLiteral("Salvo em %1 (não foi possível copiar: %2)").arg(savedPath, clipboardError), 7000);
    } else if (m_settings.copyAfterCapture) {
        statusBar()->showMessage(QStringLiteral("Salvo em %1 e copiado para a área de transferência.").arg(savedPath), 6000);
    } else {
        statusBar()->showMessage(QStringLiteral("Salvo em %1").arg(savedPath), 5000);
    }
    return true;
}

void EditorWindow::closeEvent(QCloseEvent* event)
{
    if (!m_dirty) {
        event->accept();
        return;
    }

    QMessageBox messageBox(this);
    messageBox.setWindowTitle(QStringLiteral("Captura não salva"));
    messageBox.setIcon(QMessageBox::Question);
    messageBox.setTextFormat(Qt::PlainText);
    messageBox.setText(QStringLiteral("Deseja salvar a captura antes de fechar?"));
    messageBox.setInformativeText(m_currentPath.isEmpty()
                                      ? QStringLiteral("A captura ainda não foi salva.")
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
