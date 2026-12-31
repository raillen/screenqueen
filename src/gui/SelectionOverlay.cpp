#include "gui/SelectionOverlay.h"
#include "core/I18n.h"

#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "gui/OverlayToolbar.h"
#include "gui/ColorPickerPopover.h"
#include "gui/SaveFileDialog.h"

#include <QColorDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QIcon>
#include <QKeyEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QSet>
#include <QTextEdit>
#include <QTextStream>

#include <algorithm>
#include <array>

namespace {

constexpr int kMinSelectionSize = 3;
constexpr int kMinResizedSize = 8;
constexpr int kMaxUndoStates = 80;
constexpr qint64 kMaxUndoMemoryBytes = 128LL * 1024LL * 1024LL;
constexpr double kHandleDrawSize = 7.0;
constexpr double kHandleHitRadius = 11.0;
constexpr int kTopBarMargin = 24;
constexpr int kToolbarMargin = 18;
constexpr int kEdgeClampMargin = 12;

} // namespace

SelectionOverlay::SelectionOverlay(const QImage& image, const SelectionOverlayOptions& options, QWidget* parent)
    : QDialog(parent)
    , m_image(image)
    , m_options(options)
{
    m_options.settings.validate();
    m_color = m_options.settings.annotationColor.isValid()
        ? m_options.settings.annotationColor
        : QColor(QStringLiteral("#f97316"));
    m_strokeWidth = std::clamp(m_options.settings.annotationWidth, 1, 40);

    setWindowTitle(I18n::text("app.overlayWindowTitle"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/screenqueen.svg")));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setModal(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    setObjectName(QStringLiteral("selectionOverlay"));

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(2600);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        m_toastMessage.clear();
        update();
    });

    precomputeBlurredBackdrop();
    createChrome();

    if (m_options.initialSelection.isValid() && !m_image.isNull()) {
        const QRect clamped = m_options.initialSelection.normalized().intersected(m_image.rect());
        if (clamped.width() >= kMinSelectionSize && clamped.height() >= kMinSelectionSize) {
            m_selection = clamped;
            m_hasConfirmedSelection = true;
        }
    }

    updateToolbarState();
    positionChrome();
}

void SelectionOverlay::precomputeBlurredBackdrop()
{
    if (m_image.isNull()) {
        m_blurredBackdrop = QImage();
        return;
    }
    const QSize tiny(std::max(1, m_image.width() / 22), std::max(1, m_image.height() / 22));
    const QSize mid(std::max(2, m_image.width() / 10), std::max(2, m_image.height() / 10));
    m_blurredBackdrop = m_image
                            .scaled(tiny, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .scaled(mid, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

QRect SelectionOverlay::selection() const
{
    return m_selection;
}

void SelectionOverlay::setSelection(const QRect& rectangle)
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }
    if (m_image.isNull()) {
        m_selection = QRect();
        m_hasConfirmedSelection = false;
        positionChrome();
        update();
        return;
    }
    const QRect clamped = rectangle.normalized().intersected(m_image.rect());
    if (clamped.width() >= kMinSelectionSize && clamped.height() >= kMinSelectionSize) {
        m_selection = clamped;
        m_hasConfirmedSelection = true;
    } else {
        m_selection = QRect();
        m_hasConfirmedSelection = false;
    }
    updateToolbarState();
    positionChrome();
    update();
}

QImage SelectionOverlay::croppedImage() const
{
    const QRect rectangle = m_selection.intersected(m_image.rect());
    if (rectangle.width() < 1 || rectangle.height() < 1) {
        return QImage();
    }
    return m_image.copy(rectangle);
}

QImage SelectionOverlay::croppedAnnotatedImage() const
{
    const QRect rectangle = m_selection.intersected(m_image.rect());
    if (rectangle.width() < 1 || rectangle.height() < 1) {
        return QImage();
    }
    return AnnotationRenderer::renderFlattened(m_image, m_annotations, rectangle);
}

AnnotationTool SelectionOverlay::tool() const
{
    return m_tool;
}

void SelectionOverlay::setTool(AnnotationTool tool)
{
    if (m_inlineTextEdit != nullptr && tool != AnnotationTool::Text) {
        commitInlineText();
    }
    cancelCurrentInteraction();
    m_tool = tool;
    hideToolOptions();
    if (m_colorPicker != nullptr && m_colorPicker->isVisible()) m_colorPicker->hide();
    updateToolbarState();
    updateCursorForPosition(mapFromGlobal(QCursor::pos()));
    update();
}

QColor SelectionOverlay::color() const
{
    return m_color;
}

void SelectionOverlay::setColor(const QColor& color)
{
    if (!color.isValid()) {
        return;
    }
    m_color = color;
    if (m_inlineTextEdit != nullptr) {
        updateInlineTextStyle();
    }
    updateToolbarState();
    update();
}

int SelectionOverlay::strokeWidth() const
{
    return m_strokeWidth;
}

void SelectionOverlay::setStrokeWidth(int width)
{
    m_strokeWidth = std::clamp(width, 1, 40);
    if (m_inlineTextEdit != nullptr) {
        updateInlineTextStyle();
        adjustInlineTextGeometry();
    }
    if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
        m_optionsPopover->configure(m_tool, m_strokeWidth, m_fillShapes);
        positionChrome();
    }
}

bool SelectionOverlay::fillShapes() const
{
    return m_fillShapes;
}

void SelectionOverlay::setFillShapes(bool filled)
{
    m_fillShapes = filled;
    if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
        m_optionsPopover->configure(m_tool, m_strokeWidth, m_fillShapes);
        positionChrome();
    }
}

bool SelectionOverlay::hasAnnotations() const
{
    return !m_annotations.isEmpty();
}

bool SelectionOverlay::canUndo() const
{
    return !m_undoStates.isEmpty();
}

bool SelectionOverlay::canRedo() const
{
    return !m_redoStates.isEmpty();
}

void SelectionOverlay::undo()
{
    if (m_inlineTextEdit != nullptr) {
        cancelInlineText();
        return;
    }
    if (m_undoStates.isEmpty()) {
        return;
    }
    cancelCurrentInteraction();
    m_redoStates.append({m_selection, m_annotations});
    const HistoryState previous = m_undoStates.takeLast();
    m_selection = previous.selection;
    m_annotations = previous.annotations;
    m_hasConfirmedSelection = m_selection.width() >= kMinSelectionSize && m_selection.height() >= kMinSelectionSize;
    updateToolbarState();
    positionChrome();
    update();
}

void SelectionOverlay::redo()
{
    if (m_inlineTextEdit != nullptr) {
        cancelInlineText();
    }
    if (m_redoStates.isEmpty()) {
        return;
    }
    cancelCurrentInteraction();
    m_undoStates.append({m_selection, m_annotations});
    const HistoryState next = m_redoStates.takeLast();
    m_selection = next.selection;
    m_annotations = next.annotations;
    m_hasConfirmedSelection = m_selection.width() >= kMinSelectionSize && m_selection.height() >= kMinSelectionSize;
    updateToolbarState();
    positionChrome();
    update();
}

void SelectionOverlay::clearAnnotations()
{
    if (m_inlineTextEdit != nullptr) {
        cancelInlineText();
    }
    if (m_annotations.isEmpty()) {
        return;
    }
    pushUndoState();
    m_annotations.clear();
    m_redoStates.clear();
    updateToolbarState();
    update();
}

void SelectionOverlay::toggleFullScreenSelection()
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }
    if (m_image.isNull()) {
        return;
    }
    QRect targetSelection;
    if (m_selection == m_image.rect()) {
        if (!m_previousSelection.isValid() || m_previousSelection == m_image.rect()) {
            return;
        }
        targetSelection = m_previousSelection.intersected(m_image.rect());
    } else {
        m_previousSelection = m_selection;
        targetSelection = m_image.rect();
    }

    pushUndoState();
    m_selection = targetSelection;
    m_hasConfirmedSelection = m_selection.width() >= kMinSelectionSize && m_selection.height() >= kMinSelectionSize;
    m_redoStates.clear();
    updateToolbarState();
    positionChrome();
    update();
}

OverlayAction SelectionOverlay::lastAction() const
{
    return m_lastAction;
}

QString SelectionOverlay::lastSavedPath() const
{
    return m_lastSavedPath;
}

QString SelectionOverlay::lastToastMessage() const
{
    return m_toastMessage;
}

void SelectionOverlay::setSaveDialogProvider(
    std::function<QString(const QString& defaultPath, const QString& preferredFormat)> provider)
{
    m_saveDialogProvider = std::move(provider);
}

void SelectionOverlay::setSuppressNotifications(bool suppress)
{
    m_suppressNotifications = suppress;
}

void SelectionOverlay::setCloseOnAction(bool closeOnAction)
{
    m_closeOnAction = closeOnAction;
}

bool SelectionOverlay::performCopy()
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }
    const QImage output = croppedAnnotatedImage();
    if (output.isNull()) {
        showToast(I18n::text("capture.selectRegionFirstCopy"), true);
        return false;
    }

    QString clipboardError;
    if (!DesktopIntegration::copyImageToClipboard(output, &clipboardError)) {
        const QString message = clipboardError.isEmpty()
            ? I18n::text("capture.couldNotCopy")
            : clipboardError;
        showToast(message, true);
        return false;
    }

    if (!m_suppressNotifications && m_options.notifyOnFinish && m_options.settings.notificationsEnabled) {
        DesktopIntegration::notify(I18n::text("capture.captureCopied"),
                                   I18n::text("msg.dimensionsPx").arg(output.width()).arg(output.height()));
    }
    finishWithAction(OverlayAction::Copied);
    return true;
}

bool SelectionOverlay::performSave(bool saveAs)
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }
    if (m_selection.width() < kMinSelectionSize || m_selection.height() < kMinSelectionSize) {
        showToast(I18n::text("capture.selectRegionFirstSave"), true);
        return false;
    }

    const QString path = saveAs ? chooseSavePath() : defaultSavePath(true);
    if (path.isEmpty()) {
        return false;
    }
    return saveAndOptionallyCopy(path, OverlayAction::Saved);
}

void SelectionOverlay::requestEditFromSelection()
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }
    if (m_selection.width() < kMinSelectionSize || m_selection.height() < kMinSelectionSize) {
        showToast(I18n::text("capture.selectRegionPrompt"), true);
        return;
    }
    const QImage output = croppedAnnotatedImage();
    if (output.isNull()) {
        return;
    }
    m_lastAction = OverlayAction::Cancelled; // saiu para o editor; não marca como captura salva
    if (m_closeOnAction) {
        accept();
    } else {
        hide();
    }
    if (m_editHandler) {
        m_editHandler(output);
    }
    emit editRequested(output);
}

bool SelectionOverlay::performCapture()
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }
    if (m_selection.width() < kMinSelectionSize || m_selection.height() < kMinSelectionSize) {
        showToast(I18n::text("capture.selectRegionPrompt"), true);
        return false;
    }
    if (m_options.settings.askWhereToSave) {
        return performSave(true);
    }
    return saveAndOptionallyCopy(defaultSavePath(true), OverlayAction::Captured);
}

bool SelectionOverlay::saveAndOptionallyCopy(const QString& requestedPath, OverlayAction action)
{
    const QImage output = croppedAnnotatedImage();
    if (output.isNull()) {
        showToast(I18n::text("capture.selectRegionFirstSave"), true);
        return false;
    }

    QString savedPath;
    QString saveError;
    if (!ImageFileWriter::saveImage(output, requestedPath, m_options.settings, &savedPath, &saveError)) {
        showToast(saveError, true);
        return false;
    }
    m_lastSavedPath = savedPath;

    QString clipboardError;
    bool copyFailed = false;
    if (m_options.settings.copyAfterCapture && m_options.copyAllowed) {
        if (!DesktopIntegration::copyImageToClipboard(output, &clipboardError)) {
            copyFailed = true;
            QTextStream(stderr) << clipboardError << '\n';
        }
    }

    if (!m_suppressNotifications && m_options.notifyOnFinish && m_options.settings.notificationsEnabled) {
        const QString message = copyFailed
            ? I18n::text("capture.copiedWithIssue").arg(savedPath, clipboardError)
            : savedPath;
        DesktopIntegration::notify(I18n::text("capture.captureSaved"), message);
    }

    m_lastAction = action;
    if (m_closeOnAction) {
        accept();
    } else if (copyFailed) {
        showToast(I18n::text("capture.savedButCopyFailed").arg(clipboardError), true);
    } else {
        showToast(I18n::text("capture.savedIn").arg(savedPath));
    }
    return true;
}

bool SelectionOverlay::saveToPath(const QString& requestedPath, QString* errorMessage)
{
    const QImage output = croppedAnnotatedImage();
    QString savedPath;
    if (!ImageFileWriter::saveImage(output, requestedPath, m_options.settings, &savedPath, errorMessage)) {
        return false;
    }
    m_lastSavedPath = savedPath;
    return true;
}

void SelectionOverlay::createChrome()
{
    m_topHintBar = new TopHintBar(this);
    connect(m_topHintBar, &TopHintBar::closeRequested, this, [this]() {
        m_lastAction = OverlayAction::Cancelled;
        reject();
    });

    m_toolbar = new FloatingToolbar(this);
    connect(m_toolbar, &FloatingToolbar::toolSelected, this, &SelectionOverlay::setTool);
    connect(m_toolbar, &FloatingToolbar::toolOptionsRequested, this, &SelectionOverlay::showToolOptions);
    connect(m_toolbar, &FloatingToolbar::fullScreenToggleRequested, this, &SelectionOverlay::toggleFullScreenSelection);
    connect(m_toolbar, &FloatingToolbar::colorSelected, this, &SelectionOverlay::setColor);
    connect(m_toolbar, &FloatingToolbar::customColorRequested, this, &SelectionOverlay::toggleColorPicker);
    connect(m_toolbar, &FloatingToolbar::undoRequested, this, &SelectionOverlay::undo);
    connect(m_toolbar, &FloatingToolbar::redoRequested, this, &SelectionOverlay::redo);
    connect(m_toolbar, &FloatingToolbar::clearRequested, this, &SelectionOverlay::clearAnnotations);
    connect(m_toolbar, &FloatingToolbar::copyRequested, this, [this]() { performCopy(); });
    connect(m_toolbar, &FloatingToolbar::saveRequested, this, [this](bool saveAs) { performSave(saveAs); });
    connect(m_toolbar, &FloatingToolbar::editRequested, this, &SelectionOverlay::requestEditFromSelection);

    m_optionsPopover = new ToolOptionsPopover(this);
    connect(m_optionsPopover, &ToolOptionsPopover::toolSelected, this, [this](AnnotationTool selectedTool) {
        m_tool = selectedTool;
        m_optionsPopover->configure(m_tool, m_strokeWidth, m_fillShapes);
        updateToolbarState();
        positionChrome();
        update();
    });
    connect(m_optionsPopover, &ToolOptionsPopover::strokeWidthSelected, this, [this](int width) {
        setStrokeWidth(width);
        hideToolOptions();
    });
    connect(m_optionsPopover, &ToolOptionsPopover::fillShapesToggled, this, &SelectionOverlay::setFillShapes);

    m_colorPicker = new ColorPickerPopover(this);
    connect(m_colorPicker, &ColorPickerPopover::colorChanged, this, &SelectionOverlay::setColor);
    connect(m_colorPicker, &ColorPickerPopover::closeRequested, this, [this]() {
        if (m_colorPicker != nullptr) {
            m_colorPicker->hide();
            update();
        }
    });
}

void SelectionOverlay::positionChrome()
{
    if (m_topHintBar != nullptr) {
        const int topX = (width() - m_topHintBar->width()) / 2;
        m_topHintBar->move(std::max(kEdgeClampMargin, topX), kTopBarMargin);
        m_topHintBar->show();
    }

    if (m_toolbar == nullptr) {
        return;
    }

    const bool showToolbar = m_hasConfirmedSelection && !m_selection.isEmpty() && !m_selectingInitial;
    m_toolbar->setVisible(showToolbar);
    if (!showToolbar) {
        hideToolOptions();
        if (m_colorPicker != nullptr) m_colorPicker->hide();
        return;
    }

    const bool useCompact = width() < m_toolbar->fullWidth() + 2 * kEdgeClampMargin;
    m_toolbar->setCompact(useCompact);

    const QRectF selected = imageToWidgetRect(m_selection);
    const int barWidth = m_toolbar->width();
    const int barHeight = m_toolbar->height();

    int barX = qRound(selected.center().x() - barWidth / 2.0);
    barX = std::clamp(barX, kEdgeClampMargin, std::max(kEdgeClampMargin, width() - barWidth - kEdgeClampMargin));

    int barY = height() - barHeight - kToolbarMargin;
    if (selected.height() >= 150.0 && selected.width() >= barWidth + 24.0) {
        barY = qRound(selected.bottom() - barHeight - kToolbarMargin);
    } else if (selected.bottom() + 14.0 + barHeight <= height() - kEdgeClampMargin) {
        barY = qRound(selected.bottom() + 14.0);
    } else if (selected.top() - 14.0 - barHeight >= m_topHintBar->geometry().bottom() + 10) {
        barY = qRound(selected.top() - 14.0 - barHeight);
    }
    barY = std::clamp(barY, m_topHintBar->geometry().bottom() + 10,
                      std::max(kEdgeClampMargin, height() - barHeight - kEdgeClampMargin));

    m_toolbar->move(barX, barY);

    if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
        const QRect buttonRect = m_toolbar->toolButtonGeometryInToolbar(m_tool);
        int popoverX = barX + buttonRect.center().x() - m_optionsPopover->width() / 2;
        popoverX = std::clamp(popoverX, kEdgeClampMargin,
                              std::max(kEdgeClampMargin, width() - m_optionsPopover->width() - kEdgeClampMargin));
        const int popoverY = std::max(m_topHintBar->geometry().bottom() + 8,
                                      barY - m_optionsPopover->height() - 10);
        m_optionsPopover->move(popoverX, popoverY);
    }
    if (m_colorPicker != nullptr && m_colorPicker->isVisible()) {
        positionColorPicker();
    }
}

void SelectionOverlay::updateToolbarState()
{
    if (m_toolbar == nullptr) {
        return;
    }
    m_toolbar->setActiveTool(m_tool);
    m_toolbar->setActiveColor(m_color);
    m_toolbar->setUndoEnabled(canUndo());
    m_toolbar->setRedoEnabled(canRedo());
    m_toolbar->setHasAnnotations(hasAnnotations());
    m_toolbar->setFullScreenSelected(!m_image.isNull() && m_selection == m_image.rect());
}

void SelectionOverlay::showToolOptions(AnnotationTool tool)
{
    if (m_optionsPopover == nullptr) {
        return;
    }
    if (m_optionsPopover->isVisible() && m_tool == tool) {
        hideToolOptions();
        return;
    }
    m_tool = tool;
    updateToolbarState();
    m_optionsPopover->configure(m_tool, m_strokeWidth, m_fillShapes);
    m_optionsPopover->show();
    positionChrome();
    m_optionsPopover->raise();
    update();
}

void SelectionOverlay::toggleColorPicker()
{
    if (m_colorPicker == nullptr || m_toolbar == nullptr || !m_toolbar->isVisible()) {
        return;
    }
    if (m_colorPicker->isVisible()) {
        m_colorPicker->hide();
        update();
        return;
    }
    hideToolOptions();
    m_colorPicker->setColor(m_color);
    m_colorPicker->show();
    m_colorPicker->raise();
    positionColorPicker();
    update();
}

void SelectionOverlay::positionColorPicker()
{
    if (m_colorPicker == nullptr || m_toolbar == nullptr) {
        return;
    }
    const int barX = m_toolbar->x();
    const int barY = m_toolbar->y();
    const QRect anchor = m_toolbar->customColorButtonGeometryInToolbar();
    int pickerX = barX + anchor.center().x() - m_colorPicker->width() / 2;
    pickerX = std::clamp(pickerX, kEdgeClampMargin, std::max(kEdgeClampMargin, width() - m_colorPicker->width() - kEdgeClampMargin));
    int pickerY = barY - m_colorPicker->height() - 10;
    if (pickerY < m_topHintBar->geometry().bottom() + 8) {
        pickerY = barY + m_toolbar->height() + 10;
    }
    pickerY = std::clamp(pickerY, m_topHintBar->geometry().bottom() + 8,
                         std::max(m_topHintBar->geometry().bottom() + 8, height() - m_colorPicker->height() - kEdgeClampMargin));
    m_colorPicker->move(pickerX, pickerY);
}

void SelectionOverlay::hideToolOptions()
{
    if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
        m_optionsPopover->hide();
        update();
    }
}

void SelectionOverlay::showToast(const QString& message, bool isError)
{
    m_toastMessage = message;
    m_toastIsError = isError;
    m_toastTimer.start();
    update();
}

double SelectionOverlay::viewScale() const
{
    if (m_image.isNull()) {
        return 1.0;
    }
    return std::min(1.0, std::min(static_cast<double>(width()) / m_image.width(),
                                  static_cast<double>(height()) / m_image.height()));
}

QPointF SelectionOverlay::viewOrigin() const
{
    const double scale = viewScale();
    return QPointF((width() - m_image.width() * scale) / 2.0,
                   (height() - m_image.height() * scale) / 2.0);
}

QPointF SelectionOverlay::widgetToImage(const QPointF& point) const
{
    const double scale = viewScale();
    if (scale <= 0.0) {
        return QPointF();
    }
    return (point - viewOrigin()) / scale;
}

QPointF SelectionOverlay::imageToWidget(const QPointF& point) const
{
    return viewOrigin() + point * viewScale();
}

QRectF SelectionOverlay::imageToWidgetRect(const QRect& rectangle) const
{
    const double scale = viewScale();
    return QRectF(viewOrigin() + QPointF(rectangle.x() * scale, rectangle.y() * scale),
                  QSizeF(rectangle.width() * scale, rectangle.height() * scale));
}

QPointF SelectionOverlay::clampToImage(const QPointF& point) const
{
    return QPointF(std::clamp(point.x(), 0.0, static_cast<double>(m_image.width())),
                   std::clamp(point.y(), 0.0, static_cast<double>(m_image.height())));
}

QPointF SelectionOverlay::clampToSelection(const QPointF& point) const
{
    if (m_selection.isEmpty()) {
        return clampToImage(point);
    }
    return QPointF(std::clamp(point.x(), static_cast<double>(m_selection.left()),
                              static_cast<double>(m_selection.right() + 1)),
                   std::clamp(point.y(), static_cast<double>(m_selection.top()),
                              static_cast<double>(m_selection.bottom() + 1)));
}

QRectF SelectionOverlay::handleRect(ResizeHandle handle, const QRectF& selectedWidgetRect) const
{
    const double half = kHandleDrawSize / 2.0;
    const double centerX = selectedWidgetRect.center().x();
    const double centerY = selectedWidgetRect.center().y();
    QPointF center;
    switch (handle) {
    case ResizeHandle::TopLeft: center = selectedWidgetRect.topLeft(); break;
    case ResizeHandle::Top: center = QPointF(centerX, selectedWidgetRect.top()); break;
    case ResizeHandle::TopRight: center = selectedWidgetRect.topRight(); break;
    case ResizeHandle::Right: center = QPointF(selectedWidgetRect.right(), centerY); break;
    case ResizeHandle::BottomRight: center = selectedWidgetRect.bottomRight(); break;
    case ResizeHandle::Bottom: center = QPointF(centerX, selectedWidgetRect.bottom()); break;
    case ResizeHandle::BottomLeft: center = selectedWidgetRect.bottomLeft(); break;
    case ResizeHandle::Left: center = QPointF(selectedWidgetRect.left(), centerY); break;
    case ResizeHandle::None: return QRectF();
    }
    return QRectF(center.x() - half, center.y() - half, kHandleDrawSize, kHandleDrawSize);
}

SelectionOverlay::ResizeHandle SelectionOverlay::hitTestHandle(const QPointF& widgetPoint) const
{
    if (!m_hasConfirmedSelection || m_selection.isEmpty()) {
        return ResizeHandle::None;
    }
    const QRectF selected = imageToWidgetRect(m_selection);
    const std::array<ResizeHandle, 8> handles = {
        ResizeHandle::TopLeft, ResizeHandle::TopRight, ResizeHandle::BottomLeft, ResizeHandle::BottomRight,
        ResizeHandle::Top, ResizeHandle::Bottom, ResizeHandle::Left, ResizeHandle::Right,
    };
    for (ResizeHandle handle : handles) {
        const QPointF center = handleRect(handle, selected).center();
        if (QLineF(widgetPoint, center).length() <= kHandleHitRadius) {
            return handle;
        }
    }
    return ResizeHandle::None;
}

Qt::CursorShape SelectionOverlay::cursorForHandle(ResizeHandle handle) const
{
    switch (handle) {
    case ResizeHandle::TopLeft:
    case ResizeHandle::BottomRight:
        return Qt::SizeFDiagCursor;
    case ResizeHandle::TopRight:
    case ResizeHandle::BottomLeft:
        return Qt::SizeBDiagCursor;
    case ResizeHandle::Left:
    case ResizeHandle::Right:
        return Qt::SizeHorCursor;
    case ResizeHandle::Top:
    case ResizeHandle::Bottom:
        return Qt::SizeVerCursor;
    case ResizeHandle::None:
        return Qt::CrossCursor;
    }
    return Qt::CrossCursor;
}

QRect SelectionOverlay::applyHandleResize(const QRect& startSelection, ResizeHandle handle, const QPointF& imagePoint) const
{
    const QPointF clamped = clampToImage(imagePoint);
    int left = startSelection.left();
    int top = startSelection.top();
    int right = startSelection.right() + 1;
    int bottom = startSelection.bottom() + 1;

    if (handle == ResizeHandle::TopLeft || handle == ResizeHandle::Left || handle == ResizeHandle::BottomLeft) {
        left = std::min(qRound(clamped.x()), right - kMinResizedSize);
    }
    if (handle == ResizeHandle::TopRight || handle == ResizeHandle::Right || handle == ResizeHandle::BottomRight) {
        right = std::max(qRound(clamped.x()), left + kMinResizedSize);
    }
    if (handle == ResizeHandle::TopLeft || handle == ResizeHandle::Top || handle == ResizeHandle::TopRight) {
        top = std::min(qRound(clamped.y()), bottom - kMinResizedSize);
    }
    if (handle == ResizeHandle::BottomLeft || handle == ResizeHandle::Bottom || handle == ResizeHandle::BottomRight) {
        bottom = std::max(qRound(clamped.y()), top + kMinResizedSize);
    }

    return QRect(left, top, right - left, bottom - top).intersected(m_image.rect());
}

void SelectionOverlay::updateCursorForPosition(const QPointF& widgetPoint)
{
    if (m_hasConfirmedSelection && !m_selection.isEmpty()) {
        const ResizeHandle handle = hitTestHandle(widgetPoint);
        if (handle != ResizeHandle::None) {
            setCursor(cursorForHandle(handle));
            return;
        }
        const QPointF imagePoint = widgetToImage(widgetPoint);
        if (m_tool == AnnotationTool::Select) {
            if (AnnotationRenderer::hitTestAnnotation(m_annotations, imagePoint) >= 0) {
                setCursor(Qt::SizeAllCursor);
                return;
            }
            if (QRectF(m_selection).contains(imagePoint)) {
                setCursor(Qt::OpenHandCursor);
                return;
            }
            setCursor(Qt::CrossCursor);
            return;
        }
        if (m_tool == AnnotationTool::Text && QRectF(m_selection).contains(imagePoint)) {
            setCursor(Qt::IBeamCursor);
            return;
        }
    }
    setCursor(Qt::CrossCursor);
}

void SelectionOverlay::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), QColor(QStringLiteral("#0d1015")));
    if (m_image.isNull()) {
        return;
    }

    const double scale = viewScale();
    const QPointF origin = viewOrigin();
    const QRectF target(origin, QSizeF(m_image.width() * scale, m_image.height() * scale));
    const bool hasSelection = !m_selection.isEmpty();
    const QRectF selected = hasSelection ? imageToWidgetRect(m_selection) : QRectF();

    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(target, m_image);

    paintBackdrop(painter, selected);

    if (hasSelection) {
        painter.save();
        painter.translate(origin);
        painter.scale(scale, scale);
        painter.setClipRect(QRectF(m_selection));
        painter.setRenderHint(QPainter::Antialiasing, true);
        for (const Annotation& annotation : m_annotations) {
            AnnotationRenderer::paintAnnotation(painter, annotation);
        }
        if (m_drawingAnnotation && m_tool != AnnotationTool::Crop) {
            Annotation preview = currentPreviewAnnotation();
            preview.color.setAlpha(220);
            if (m_tool == AnnotationTool::Pixelate || m_tool == AnnotationTool::Blur) {
                QPen pen(preview.color, 1.5, Qt::DashLine);
                painter.setPen(pen);
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(QRectF(m_dragStartImage, m_dragCurrentImage).normalized());
            } else {
                AnnotationRenderer::paintAnnotation(painter, preview);
            }
        }
        painter.restore();

        paintSelectionChrome(painter, selected);
        paintDimensionBadge(painter, selected);
    }

    if (m_tool == AnnotationTool::Crop && m_drawingAnnotation && m_hasConfirmedSelection) {
        const QRectF cropPreview = imageToWidgetRect(
            QRectF(m_dragStartImage, m_dragCurrentImage).normalized().toAlignedRect().intersected(m_image.rect()));
        painter.setPen(QPen(QColor(QStringLiteral("#60a5fa")), 1.6, Qt::DashLine));
        painter.setBrush(QColor(96, 165, 250, 28));
        painter.drawRect(cropPreview);
    }

    paintChromeShadows(painter);
    paintToast(painter);
}

void SelectionOverlay::paintBackdrop(QPainter& painter, const QRectF& selectedWidgetRect) const
{
    if (selectedWidgetRect.isEmpty()) {
        painter.fillRect(rect(), QColor(10, 13, 18, 92));
        return;
    }

    QPainterPath scrim;
    scrim.setFillRule(Qt::OddEvenFill);
    scrim.addRect(QRectF(rect()));
    scrim.addRect(selectedWidgetRect);
    painter.fillPath(scrim, QColor(10, 13, 18, 150));
}

void SelectionOverlay::paintSelectionChrome(QPainter& painter, const QRectF& selectedWidgetRect) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    painter.setPen(QPen(QColor(0, 0, 0, 110), 2.5, Qt::SolidLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(selectedWidgetRect.adjusted(0.5, 0.5, -0.5, -0.5));

    QPen dashPen(QColor(QStringLiteral("#f8fafc")), 1.5, Qt::CustomDashLine);
    dashPen.setDashPattern({5.5, 4.5});
    painter.setPen(dashPen);
    painter.drawRect(selectedWidgetRect.adjusted(0.5, 0.5, -0.5, -0.5));

    if (!m_selectingInitial) {
        painter.setRenderHint(QPainter::Antialiasing, true);
        const std::array<ResizeHandle, 8> handles = {
            ResizeHandle::TopLeft, ResizeHandle::Top, ResizeHandle::TopRight, ResizeHandle::Right,
            ResizeHandle::BottomRight, ResizeHandle::Bottom, ResizeHandle::BottomLeft, ResizeHandle::Left,
        };
        for (ResizeHandle handle : handles) {
            const QRectF box = handleRect(handle, selectedWidgetRect);
            painter.setPen(QPen(QColor(0, 0, 0, 120), 1.0));
            painter.setBrush(QColor(QStringLiteral("#ffffff")));
            painter.drawRoundedRect(box, 1.2, 1.2);
        }
    }
    painter.restore();
}

void SelectionOverlay::paintDimensionBadge(QPainter& painter, const QRectF& selectedWidgetRect) const
{
    if (!m_options.settings.showSelectionDimensions) {
        return;
    }
    const QString text = I18n::text("msg.dimensionsPx").arg(m_selection.width()).arg(m_selection.height());
    QFont font = painter.font();
    font.setPixelSize(11);
    font.setWeight(QFont::DemiBold);
    const QFontMetrics metrics(font);
    const int badgeWidth = metrics.horizontalAdvance(text) + 16;
    const int badgeHeight = 22;

    double badgeX = selectedWidgetRect.left();
    double badgeY = selectedWidgetRect.top() - badgeHeight - 8.0;
    const int topBarBottom = m_topHintBar != nullptr ? m_topHintBar->geometry().bottom() + 8 : 64;
    if (badgeY < 8.0 || (QRectF(badgeX, badgeY, badgeWidth, badgeHeight).intersects(
            m_topHintBar != nullptr ? QRectF(m_topHintBar->geometry()).adjusted(-6, -4, 6, 4) : QRectF()))) {
        badgeX = selectedWidgetRect.left() + 10.0;
        badgeY = std::max(static_cast<double>(topBarBottom), selectedWidgetRect.top() + 10.0);
    }
    badgeX = std::clamp(badgeX, 8.0, std::max(8.0, static_cast<double>(width() - badgeWidth - 8)));

    const QRectF badgeRect(badgeX, badgeY, badgeWidth, badgeHeight);
    OverlayStyle::paintDropShadow(painter, badgeRect, 7.0, 6);
    paintBackdropBlur(painter, badgeRect, 7.0);
    OverlayStyle::paintFloatingPill(painter, badgeRect, 7.0, false);

    painter.save();
    painter.setFont(font);
    painter.setPen(QColor(QStringLiteral("#f1f5f9")));
    painter.drawText(badgeRect, Qt::AlignCenter, text);
    painter.restore();
}

void SelectionOverlay::paintBackdropBlur(QPainter& painter, const QRectF& widgetRectangle, double radius) const
{
    if (m_blurredBackdrop.isNull() || m_image.isNull()
        || widgetRectangle.width() < 2.0 || widgetRectangle.height() < 2.0) {
        return;
    }

    const QRectF imageRect(widgetToImage(widgetRectangle.topLeft()), widgetToImage(widgetRectangle.bottomRight()));
    const QRect source = imageRect.toAlignedRect().intersected(m_image.rect());
    if (source.width() < 2 || source.height() < 2) {
        return;
    }

    const double scaleX = static_cast<double>(m_blurredBackdrop.width()) / m_image.width();
    const double scaleY = static_cast<double>(m_blurredBackdrop.height()) / m_image.height();
    const QRectF blurSource(source.x() * scaleX, source.y() * scaleY,
                            source.width() * scaleX, source.height() * scaleY);
    const QRectF targetRect = imageToWidgetRect(source);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clipPath;
    clipPath.addRoundedRect(widgetRectangle.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    painter.setClipPath(clipPath);
    painter.drawImage(targetRect, m_blurredBackdrop, blurSource);
    painter.restore();
}

void SelectionOverlay::paintChromeShadows(QPainter& painter) const
{
    if (m_topHintBar != nullptr && m_topHintBar->isVisible()) {
        const QRectF topRect(m_topHintBar->geometry());
        OverlayStyle::paintDropShadow(painter, topRect, 11.0, 9);
        paintBackdropBlur(painter, topRect, 11.0);
    }
    if (m_toolbar != nullptr && m_toolbar->isVisible()) {
        const QRectF toolbarRect(m_toolbar->geometry());
        OverlayStyle::paintDropShadow(painter, toolbarRect, 14.0, 10);
        paintBackdropBlur(painter, toolbarRect, 14.0);
    }
    if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
        const QRectF popoverRect(m_optionsPopover->geometry());
        OverlayStyle::paintDropShadow(painter, popoverRect, 10.0, 8);
        paintBackdropBlur(painter, popoverRect, 10.0);
    }
    if (m_colorPicker != nullptr && m_colorPicker->isVisible()) {
        const QRectF pickerRect(m_colorPicker->geometry());
        OverlayStyle::paintDropShadow(painter, pickerRect, 12.0, 9);
        paintBackdropBlur(painter, pickerRect, 12.0);
    }
}

void SelectionOverlay::paintToast(QPainter& painter) const
{
    if (m_toastMessage.isEmpty()) {
        return;
    }

    QFont font = painter.font();
    font.setPixelSize(12);
    font.setWeight(QFont::Medium);
    const QFontMetrics metrics(font);
    const int toastWidth = std::min(width() - 32, metrics.horizontalAdvance(m_toastMessage) + 28);
    const int toastHeight = 32;
    const int toastX = (width() - toastWidth) / 2;
    const int toastY = (m_toolbar != nullptr && m_toolbar->isVisible())
        ? m_toolbar->geometry().top() - toastHeight - 12
        : height() - toastHeight - 28;
    const QRectF toastRect(toastX, std::max(72, toastY), toastWidth, toastHeight);

    OverlayStyle::paintDropShadow(painter, toastRect, 9.0, 5);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(m_toastIsError ? QColor(248, 113, 113, 170) : QColor(255, 255, 255, 42), 1.0));
    painter.setBrush(m_toastIsError ? QColor(69, 20, 24, 232) : QColor(26, 30, 38, 232));
    painter.drawRoundedRect(toastRect, 9.0, 9.0);
    painter.setFont(font);
    painter.setPen(m_toastIsError ? QColor(QStringLiteral("#fecaca")) : QColor(QStringLiteral("#f1f5f9")));
    painter.drawText(toastRect.adjusted(10, 0, -10, 0), Qt::AlignCenter, m_toastMessage);
    painter.restore();
}

void SelectionOverlay::updateInlineTextStyle()
{
    if (m_inlineTextEdit == nullptr) {
        return;
    }
    QFont font = AnnotationRenderer::annotationTextFont(m_strokeWidth);
    font.setPixelSize(std::max(8, qRound(AnnotationRenderer::textPixelSize(m_strokeWidth) * viewScale())));
    m_inlineTextEdit->setFont(font);

    const QString cssColor = QStringLiteral("rgba(%1, %2, %3, %4)")
                                 .arg(m_color.red())
                                 .arg(m_color.green())
                                 .arg(m_color.blue())
                                 .arg(m_color.alpha());
    m_inlineTextEdit->setStyleSheet(QStringLiteral(
        "QTextEdit {"
        "  color: %1;"
        "  background: rgba(15, 18, 24, 155);"
        "  border: 1px dashed rgba(255, 255, 255, 150);"
        "  border-radius: 6px;"
        "  padding: 2px 6px;"
        "}").arg(cssColor));
}

void SelectionOverlay::adjustInlineTextGeometry()
{
    if (m_inlineTextEdit == nullptr) {
        return;
    }
    const QFontMetrics metrics(m_inlineTextEdit->font());
    const QString content = m_inlineTextEdit->toPlainText();
    const QStringList lines = content.split(QLatin1Char('\n'));
    int maxLineWidth = 100;
    for (const QString& line : lines) {
        maxLineWidth = std::max(maxLineWidth, metrics.horizontalAdvance(line) + 28);
    }

    const int desiredWidth = std::clamp(maxLineWidth, 100, std::max(100, width() - 24));
    const int minHeight = metrics.lineSpacing() + 14;
    const int maxHeight = std::max(minHeight, height() - 24);
    const int desiredHeight = std::clamp(
        metrics.lineSpacing() * static_cast<int>(std::max<qsizetype>(1, lines.size())) + 14,
        minHeight, maxHeight);
    const QPointF widgetOrigin = imageToWidget(m_inlineTextImageOrigin);
    const int positionX = std::clamp(qRound(widgetOrigin.x()), 12,
                                     std::max(12, width() - desiredWidth - 12));
    const int positionY = std::clamp(qRound(widgetOrigin.y()), 12,
                                     std::max(12, height() - desiredHeight - 12));
    m_inlineTextEdit->setGeometry(positionX, positionY, desiredWidth, desiredHeight);
}

void SelectionOverlay::beginInlineText(const QPointF& imagePoint)
{
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
    }

    m_inlineTextImageOrigin = clampToSelection(imagePoint);
    m_inlineTextEdit = new QTextEdit(this);
    m_inlineTextEdit->setObjectName(QStringLiteral("inlineTextEdit"));
    m_inlineTextEdit->setFrameStyle(QFrame::NoFrame);
    m_inlineTextEdit->setAcceptRichText(false);
    m_inlineTextEdit->setLineWrapMode(QTextEdit::NoWrap);
    m_inlineTextEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_inlineTextEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_inlineTextEdit->setPlaceholderText(I18n::text("overlay.typeHere"));

    updateInlineTextStyle();
    adjustInlineTextGeometry();
    connect(m_inlineTextEdit, &QTextEdit::textChanged, this, [this]() {
        adjustInlineTextGeometry();
    });
    m_inlineTextEdit->installEventFilter(this);
    m_inlineTextEdit->show();
    m_inlineTextEdit->setFocus();
}

void SelectionOverlay::commitInlineText()
{
    if (m_inlineTextEdit == nullptr) {
        return;
    }
    const QString text = m_inlineTextEdit->toPlainText().trimmed();
    QTextEdit* editor = m_inlineTextEdit;
    m_inlineTextEdit = nullptr;
    editor->removeEventFilter(this);
    editor->hide();
    editor->setObjectName(QString());
    editor->deleteLater();

    if (!text.isEmpty()) {
        Annotation annotation = buildAnnotation(AnnotationTool::Text, {m_inlineTextImageOrigin});
        annotation.text = text;
        pushUndoState();
        m_annotations.append(std::move(annotation));
        m_redoStates.clear();
        updateToolbarState();
    }
    setFocus();
    update();
}

void SelectionOverlay::cancelInlineText()
{
    if (m_inlineTextEdit == nullptr) {
        return;
    }
    QTextEdit* editor = m_inlineTextEdit;
    m_inlineTextEdit = nullptr;
    editor->removeEventFilter(this);
    editor->hide();
    editor->setObjectName(QString());
    editor->deleteLater();
    setFocus();
    update();
}

bool SelectionOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_inlineTextEdit && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            cancelInlineText();
            return true;
        }
        if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)
            && !(keyEvent->modifiers() & Qt::ShiftModifier)) {
            commitInlineText();
            return true;
        }
        if (keyEvent->modifiers().testFlag(Qt::ControlModifier) && keyEvent->key() == Qt::Key_S) {
            const bool saveAs = keyEvent->modifiers().testFlag(Qt::ShiftModifier);
            commitInlineText();
            performSave(saveAs);
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SelectionOverlay::mousePressEvent(QMouseEvent* event)
{
    if (m_image.isNull()) {
        return;
    }
    if (event->button() == Qt::RightButton) {
        if (m_inlineTextEdit != nullptr) {
            cancelInlineText();
            return;
        }
        if (m_colorPicker != nullptr && m_colorPicker->isVisible()) {
            m_colorPicker->hide();
            update();
            return;
        }
        if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
            hideToolOptions();
            return;
        }
        cancelCurrentInteraction();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }

    if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
        hideToolOptions();
    }
    if (m_colorPicker != nullptr && m_colorPicker->isVisible()) {
        const QPoint posInPicker = m_colorPicker->mapFromParent(event->pos());
        if (!m_colorPicker->rect().contains(posInPicker)) {
            m_colorPicker->hide();
            update();
        }
    }
    if (m_inlineTextEdit != nullptr) {
        commitInlineText();
        return;
    }

    setFocus();
    const QPointF widgetPoint = event->position();
    const QPointF imagePoint = widgetToImage(widgetPoint);

    const ResizeHandle handle = hitTestHandle(widgetPoint);
    if (handle != ResizeHandle::None) {
        m_pendingHistorySnapshot = {m_selection, m_annotations};
        m_hasPendingSnapshot = true;
        m_resizingSelection = true;
        m_activeHandle = handle;
        m_dragStartSelection = m_selection;
        setCursor(cursorForHandle(handle));
        return;
    }

    if (!m_hasConfirmedSelection) {
        if (!QRectF(0, 0, m_image.width(), m_image.height()).contains(imagePoint)) {
            return;
        }
        m_selectingInitial = true;
        m_dragStartImage = clampToImage(imagePoint);
        m_dragCurrentImage = m_dragStartImage;
        m_selection = QRect();
        positionChrome();
        update();
        return;
    }

    if (m_tool == AnnotationTool::Crop) {
        m_drawingAnnotation = true;
        m_dragStartImage = clampToImage(imagePoint);
        m_dragCurrentImage = m_dragStartImage;
        update();
        return;
    }

    if (m_tool == AnnotationTool::Select) {
        const int hitIndex = AnnotationRenderer::hitTestAnnotation(m_annotations, imagePoint);
        if (hitIndex >= 0) {
            m_pendingHistorySnapshot = {m_selection, m_annotations};
            m_hasPendingSnapshot = true;
            m_draggingAnnotationIndex = hitIndex;
            m_annotationMoved = false;
            m_annotationDragStartImage = clampToImage(imagePoint);
            m_annotationDragLastImage = m_annotationDragStartImage;
            m_dragStartAnnotationRect = m_annotations[hitIndex].rectangle.toAlignedRect();
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        if (QRectF(m_selection).contains(imagePoint)) {
            m_pendingHistorySnapshot = {m_selection, m_annotations};
            m_hasPendingSnapshot = true;
            m_movingSelection = true;
            m_dragStartSelection = m_selection;
            m_dragStartImage = clampToImage(imagePoint);
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        m_pendingHistorySnapshot = {m_selection, m_annotations};
        m_hasPendingSnapshot = true;
        m_selectingInitial = true;
        m_dragStartImage = clampToImage(imagePoint);
        m_dragCurrentImage = m_dragStartImage;
        m_selection = QRect();
        positionChrome();
        update();
        return;
    }

    if (!QRectF(m_selection).contains(imagePoint)) {
        return;
    }

    if (m_tool == AnnotationTool::Text) {
        beginInlineText(imagePoint);
        return;
    }

    if (m_tool == AnnotationTool::Marker) {
        Annotation marker = buildAnnotation(AnnotationTool::Marker, {clampToSelection(imagePoint)});
        marker.markerNumber = AnnotationRenderer::nextMarkerNumber(m_annotations);
        pushUndoState();
        m_annotations.append(std::move(marker));
        m_redoStates.clear();
        updateToolbarState();
        update();
        return;
    }

    m_drawingAnnotation = true;
    m_dragStartImage = clampToSelection(imagePoint);
    m_dragCurrentImage = m_dragStartImage;
    m_freehandPoints.clear();
    if (m_tool == AnnotationTool::Pen || m_tool == AnnotationTool::Highlighter) {
        m_freehandPoints.append(m_dragStartImage);
    }
    update();
}

void SelectionOverlay::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF widgetPoint = event->position();
    const QPointF imagePoint = widgetToImage(widgetPoint);

    if (m_resizingSelection) {
        m_selection = applyHandleResize(m_dragStartSelection, m_activeHandle, imagePoint);
        positionChrome();
        update();
        return;
    }

    if (m_movingSelection) {
        const QPoint delta = (clampToImage(imagePoint) - m_dragStartImage).toPoint();
        QRect moved = m_dragStartSelection.translated(delta);
        if (moved.left() < 0) moved.moveLeft(0);
        if (moved.top() < 0) moved.moveTop(0);
        if (moved.right() >= m_image.width()) moved.moveRight(m_image.width() - 1);
        if (moved.bottom() >= m_image.height()) moved.moveBottom(m_image.height() - 1);
        m_selection = moved;
        positionChrome();
        update();
        return;
    }

    if (m_draggingAnnotationIndex >= 0 && m_draggingAnnotationIndex < m_annotations.size()) {
        const QPointF clamped = clampToImage(imagePoint);
        Annotation& annotation = m_annotations[m_draggingAnnotationIndex];
        if (annotation.tool == AnnotationTool::Blur || annotation.tool == AnnotationTool::Pixelate) {
            const QPoint totalDelta = (clamped - m_annotationDragStartImage).toPoint();
            if (!totalDelta.isNull() || m_annotationMoved) {
                QRect moved = m_dragStartAnnotationRect.translated(totalDelta);
                if (moved.left() < 0) moved.moveLeft(0);
                if (moved.top() < 0) moved.moveTop(0);
                if (moved.right() >= m_image.width()) moved.moveRight(m_image.width() - 1);
                if (moved.bottom() >= m_image.height()) moved.moveBottom(m_image.height() - 1);
                if (moved != annotation.rectangle.toAlignedRect()) {
                    m_annotationMoved = true;
                    annotation.rectangle = QRectF(moved);
                    annotation.effectPatch = QImage();
                    update();
                }
            }
            return;
        }

        const QPointF delta = clamped - m_annotationDragLastImage;
        if (!delta.isNull()) {
            m_annotationDragLastImage = clamped;
            m_annotationMoved = true;
            AnnotationRenderer::translateAnnotation(annotation, delta);
            update();
        }
        return;
    }

    if (m_selectingInitial) {
        m_dragCurrentImage = clampToImage(imagePoint);
        m_selection = QRectF(m_dragStartImage, m_dragCurrentImage).normalized().toAlignedRect().intersected(m_image.rect());
        update();
        return;
    }

    if (m_drawingAnnotation) {
        m_dragCurrentImage = (m_tool == AnnotationTool::Crop)
            ? clampToImage(imagePoint)
            : clampToSelection(imagePoint);
        if ((m_tool == AnnotationTool::Pen || m_tool == AnnotationTool::Highlighter) && !m_freehandPoints.isEmpty()) {
            if (QLineF(m_freehandPoints.constLast(), m_dragCurrentImage).length() >= 0.4) {
                m_freehandPoints.append(m_dragCurrentImage);
            }
        }
        update();
        return;
    }

    updateCursorForPosition(widgetPoint);
}

void SelectionOverlay::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }

    const QPointF imagePoint = widgetToImage(event->position());

    if (m_resizingSelection) {
        m_resizingSelection = false;
        m_activeHandle = ResizeHandle::None;
        if (m_hasPendingSnapshot && m_selection != m_pendingHistorySnapshot.selection) {
            pushUndoSnapshot(m_pendingHistorySnapshot);
            m_redoStates.clear();
        }
        m_hasPendingSnapshot = false;
        updateToolbarState();
        positionChrome();
        updateCursorForPosition(event->position());
        update();
        return;
    }

    if (m_movingSelection) {
        m_movingSelection = false;
        if (m_hasPendingSnapshot && m_selection != m_pendingHistorySnapshot.selection) {
            pushUndoSnapshot(m_pendingHistorySnapshot);
            m_redoStates.clear();
        }
        m_hasPendingSnapshot = false;
        updateToolbarState();
        positionChrome();
        updateCursorForPosition(event->position());
        update();
        return;
    }

    if (m_draggingAnnotationIndex >= 0) {
        const int draggedIndex = m_draggingAnnotationIndex;
        m_draggingAnnotationIndex = -1;
        if (draggedIndex < m_annotations.size() && m_annotationMoved) {
            AnnotationRenderer::refreshEffectPatch(m_annotations[draggedIndex], m_image);
        }
        if (m_hasPendingSnapshot && m_annotationMoved) {
            pushUndoSnapshot(m_pendingHistorySnapshot);
            m_redoStates.clear();
        }
        m_annotationMoved = false;
        m_hasPendingSnapshot = false;
        updateToolbarState();
        updateCursorForPosition(event->position());
        update();
        return;
    }

    if (m_selectingInitial) {
        m_selectingInitial = false;
        m_dragCurrentImage = clampToImage(imagePoint);
        const QRect selected = QRectF(m_dragStartImage, m_dragCurrentImage)
                                   .normalized().toAlignedRect().intersected(m_image.rect());
        if (selected.width() >= kMinSelectionSize && selected.height() >= kMinSelectionSize) {
            if (m_hasPendingSnapshot) {
                pushUndoSnapshot(m_pendingHistorySnapshot);
                m_redoStates.clear();
            }
            m_selection = selected;
            m_hasConfirmedSelection = true;
        } else if (m_hasPendingSnapshot) {
            m_selection = m_pendingHistorySnapshot.selection;
            m_hasConfirmedSelection = m_selection.width() >= kMinSelectionSize && m_selection.height() >= kMinSelectionSize;
        }
        m_hasPendingSnapshot = false;
        updateToolbarState();
        positionChrome();
        updateCursorForPosition(event->position());
        update();
        return;
    }

    if (m_drawingAnnotation) {
        m_dragCurrentImage = (m_tool == AnnotationTool::Crop)
            ? clampToImage(imagePoint)
            : clampToSelection(imagePoint);
        finishDrawingAnnotation();
    }
}

void SelectionOverlay::finishDrawingAnnotation()
{
    m_drawingAnnotation = false;

    if (m_tool == AnnotationTool::Crop) {
        const QRect cropped = QRectF(m_dragStartImage, m_dragCurrentImage)
                                  .normalized().toAlignedRect().intersected(m_image.rect());
        if (cropped.width() >= kMinResizedSize && cropped.height() >= kMinResizedSize) {
            pushUndoState();
            m_previousSelection = m_selection;
            m_selection = cropped;
            m_hasConfirmedSelection = true;
            m_redoStates.clear();
            m_tool = AnnotationTool::Pen;
        }
        updateToolbarState();
        positionChrome();
        update();
        return;
    }

    Annotation annotation = currentPreviewAnnotation();
    if (annotation.tool == AnnotationTool::Pixelate || annotation.tool == AnnotationTool::Blur) {
        const QRect area = QRectF(m_dragStartImage, m_dragCurrentImage).normalized().toAlignedRect().intersected(m_image.rect());
        if (area.width() < 6 || area.height() < 6) {
            update();
            return;
        }
        annotation.rectangle = area;
        AnnotationRenderer::refreshEffectPatch(annotation, m_image);
        pushUndoState();
        m_annotations.append(std::move(annotation));
        m_redoStates.clear();
        updateToolbarState();
        update();
        return;
    }

    if (annotation.tool == AnnotationTool::Pen || annotation.tool == AnnotationTool::Highlighter) {
        if (annotation.points.isEmpty()) {
            update();
            return;
        }
    } else if (annotation.points.size() < 2) {
        update();
        return;
    } else {
        const QPointF first = annotation.points.first();
        const QPointF last = annotation.points.last();
        if ((annotation.tool == AnnotationTool::Line || annotation.tool == AnnotationTool::Arrow)
            && QLineF(first, last).length() < 3.0) {
            update();
            return;
        }
        if ((annotation.tool == AnnotationTool::Rectangle || annotation.tool == AnnotationTool::Ellipse)
            && (std::abs(last.x() - first.x()) < 3.0 || std::abs(last.y() - first.y()) < 3.0)) {
            update();
            return;
        }
    }

    pushUndoState();
    m_annotations.append(std::move(annotation));
    m_redoStates.clear();
    m_freehandPoints.clear();
    updateToolbarState();
    update();
}

Annotation SelectionOverlay::buildAnnotation(AnnotationTool tool, const QVector<QPointF>& points) const
{
    return AnnotationRenderer::createAnnotation({tool, m_color, m_strokeWidth, m_fillShapes}, points);
}

Annotation SelectionOverlay::currentPreviewAnnotation() const
{
    const QVector<QPointF> points = (m_tool == AnnotationTool::Pen || m_tool == AnnotationTool::Highlighter)
        ? m_freehandPoints
        : QVector<QPointF>{m_dragStartImage, m_dragCurrentImage};
    return buildAnnotation(m_tool, points);
}

void SelectionOverlay::pushUndoState()
{
    pushUndoSnapshot({m_selection, m_annotations});
}

void SelectionOverlay::pushUndoSnapshot(const HistoryState& snapshot)
{
    m_undoStates.append(snapshot);
    pruneUndoStates();
}

void SelectionOverlay::pruneUndoStates()
{
    while (m_undoStates.size() > kMaxUndoStates) {
        m_undoStates.remove(0);
    }
    while (m_undoStates.size() > 1) {
        QSet<qint64> countedKeys;
        qint64 totalBytes = 0;
        for (const HistoryState& state : m_undoStates) {
            for (const Annotation& annotation : state.annotations) {
                if (!annotation.effectPatch.isNull()) {
                    const qint64 key = annotation.effectPatch.cacheKey();
                    if (!countedKeys.contains(key)) {
                        countedKeys.insert(key);
                        totalBytes += annotation.effectPatch.sizeInBytes();
                    }
                }
            }
        }
        if (totalBytes <= kMaxUndoMemoryBytes) {
            break;
        }
        m_undoStates.remove(0);
    }
}

void SelectionOverlay::cancelCurrentInteraction()
{
    const bool hadInteraction = m_selectingInitial || m_movingSelection || m_resizingSelection
        || m_drawingAnnotation || m_draggingAnnotationIndex >= 0 || m_hasPendingSnapshot;

    if (m_hasPendingSnapshot) {
        m_selection = m_pendingHistorySnapshot.selection;
        m_annotations = m_pendingHistorySnapshot.annotations;
        m_hasConfirmedSelection = m_selection.width() >= kMinSelectionSize && m_selection.height() >= kMinSelectionSize;
    } else if (m_selectingInitial) {
        m_selection = QRect();
        m_hasConfirmedSelection = false;
    }

    m_selectingInitial = false;
    m_movingSelection = false;
    m_resizingSelection = false;
    m_activeHandle = ResizeHandle::None;
    m_drawingAnnotation = false;
    m_draggingAnnotationIndex = -1;
    m_annotationMoved = false;
    m_hasPendingSnapshot = false;
    m_freehandPoints.clear();

    if (hadInteraction) {
        updateToolbarState();
        positionChrome();
        updateCursorForPosition(mapFromGlobal(QCursor::pos()));
        update();
    }
}

void SelectionOverlay::keyPressEvent(QKeyEvent* event)
{
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const bool hasCtrl = modifiers.testFlag(Qt::ControlModifier);
    const bool hasShift = modifiers.testFlag(Qt::ShiftModifier);

    if (event->key() == Qt::Key_Escape) {
        if (m_inlineTextEdit != nullptr) {
            cancelInlineText();
            return;
        }
        if (m_colorPicker != nullptr && m_colorPicker->isVisible()) {
            m_colorPicker->hide();
            update();
            return;
        }
        if (m_optionsPopover != nullptr && m_optionsPopover->isVisible()) {
            hideToolOptions();
            return;
        }
        if (m_drawingAnnotation || m_selectingInitial || m_movingSelection
            || m_resizingSelection || m_draggingAnnotationIndex >= 0) {
            cancelCurrentInteraction();
            return;
        }
        m_lastAction = OverlayAction::Cancelled;
        reject();
        return;
    }

    if (hasCtrl && event->key() == Qt::Key_S) {
        performSave(hasShift);
        return;
    }
    if (hasCtrl && event->key() == Qt::Key_C && !hasShift) {
        performCopy();
        return;
    }
    if (hasCtrl && event->key() == Qt::Key_Z) {
        if (hasShift) {
            redo();
        } else {
            undo();
        }
        return;
    }
    if (hasCtrl && event->key() == Qt::Key_Y) {
        redo();
        return;
    }
    if (hasCtrl && event->key() == Qt::Key_A) {
        if (!m_image.isNull() && m_selection != m_image.rect()) {
            toggleFullScreenSelection();
        }
        return;
    }

    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        requestEditFromSelection();
        return;
    }

    if (hasCtrl || !m_hasConfirmedSelection) {
        QDialog::keyPressEvent(event);
        return;
    }

    switch (event->key()) {
    case Qt::Key_V: setTool(AnnotationTool::Select); return;
    case Qt::Key_C: setTool(AnnotationTool::Crop); return;
    case Qt::Key_X: setTool(AnnotationTool::Pixelate); return;
    case Qt::Key_F: toggleFullScreenSelection(); return;
    case Qt::Key_P: setTool(AnnotationTool::Pen); return;
    case Qt::Key_H: setTool(AnnotationTool::Highlighter); return;
    case Qt::Key_A: setTool(AnnotationTool::Arrow); return;
    case Qt::Key_L: setTool(AnnotationTool::Line); return;
    case Qt::Key_R: setTool(AnnotationTool::Rectangle); return;
    case Qt::Key_E: setTool(AnnotationTool::Ellipse); return;
    case Qt::Key_T: setTool(AnnotationTool::Text); return;
    case Qt::Key_B: setTool(AnnotationTool::Blur); return;
    case Qt::Key_M: setTool(AnnotationTool::Marker); return;
    case Qt::Key_BracketLeft:
        setStrokeWidth(m_strokeWidth - 2);
        showToast(I18n::text("overlay.thicknessToast").arg(m_strokeWidth));
        return;
    case Qt::Key_BracketRight:
        setStrokeWidth(m_strokeWidth + 2);
        showToast(I18n::text("overlay.thicknessToast").arg(m_strokeWidth));
        return;
    default:
        break;
    }

    QDialog::keyPressEvent(event);
}

void SelectionOverlay::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    positionChrome();
    if (m_inlineTextEdit != nullptr) {
        updateInlineTextStyle();
        adjustInlineTextGeometry();
    }
    update();
}

QString SelectionOverlay::defaultSavePath(bool forceFreshUnique) const
{
    if (!forceFreshUnique && !m_options.suggestedPath.isEmpty()) {
        return m_options.suggestedPath;
    }
    if (!m_options.suggestedPath.isEmpty() && !QFileInfo::exists(m_options.suggestedPath)) {
        return m_options.suggestedPath;
    }
    return FileNaming::suggestedFilePath(m_options.settings.saveDirectory,
                                         m_options.settings.fileNamePattern,
                                         m_options.settings.imageFormat);
}

void SelectionOverlay::runExternalDialog(const std::function<void()>& dialogAction)
{
    const bool wasVisible = isVisible();
    const bool wasFullScreen = isFullScreen();
    if (wasVisible) {
        hide();
    }
    dialogAction();
    if (wasVisible) {
        if (wasFullScreen) {
            showFullScreen();
        } else {
            show();
        }
        raise();
        activateWindow();
    }
}

QString SelectionOverlay::chooseSavePath()
{
    const QString defaultPath = defaultSavePath(false);
    const QString preferredFormat = m_options.settings.imageFormat;

    if (m_saveDialogProvider) {
        return m_saveDialogProvider(defaultPath, preferredFormat);
    }

    hideToolOptions();
    QString path;
    runExternalDialog([&]() {
        path = SaveFileDialog::chooseSaveImagePath(nullptr, defaultPath, preferredFormat);
    });
    return path;
}

void SelectionOverlay::finishWithAction(OverlayAction action, const QString& savedPath)
{
    m_lastAction = action;
    if (!savedPath.isEmpty()) {
        m_lastSavedPath = savedPath;
    }
    if (m_closeOnAction) {
        accept();
    } else if (action == OverlayAction::Copied) {
        showToast(I18n::text("capture.copiedToClipboard"));
    } else if (!savedPath.isEmpty()) {
        showToast(I18n::text("capture.savedIn").arg(savedPath));
    }
}
