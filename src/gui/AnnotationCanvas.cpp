#include "gui/AnnotationCanvas.h"
#include "core/I18n.h"

#include <QInputDialog>
#include <QKeyEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {
constexpr qint64 kMaxCanvasUndoBytes = 128LL * 1024LL * 1024LL;
}

AnnotationCanvas::AnnotationCanvas(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(320, 240);
}

void AnnotationCanvas::setImage(const QImage& image)
{
    m_image = image;
    m_annotations.clear();
    m_undoStates.clear();
    m_redoStates.clear();
    m_fitMode = true;
    m_zoom = 1.0;
    m_origin = QPointF();
    cancelDrawing();
    update();
    emit viewChanged();
    emit annotationsChanged();
}

QImage AnnotationCanvas::image() const
{
    return m_image;
}

QImage AnnotationCanvas::flattenedImage() const
{
    return AnnotationRenderer::renderFlattened(m_image, m_annotations);
}

void AnnotationCanvas::cropToRectangle(const QRect& requestedRectangle)
{
    if (m_image.isNull()) {
        return;
    }
    const QRect rectangle = requestedRectangle.normalized().intersected(m_image.rect());
    if (rectangle.width() < 8 || rectangle.height() < 8) {
        return;
    }
    if (rectangle == m_image.rect()) {
        return;
    }

    pushUndoState();
    m_image = m_image.copy(rectangle);
    translateAnnotations(-rectangle.topLeft());
    m_redoStates.clear();
    m_fitMode = true;
    update();
    emit viewChanged();
    emit annotationsChanged();
}

void AnnotationCanvas::applyImageAdjustment(const std::function<QImage(const QImage&)>& transform)
{
    if (m_image.isNull() || !transform) {
        return;
    }
    const QImage result = transform(m_image);
    if (result.isNull()) {
        return;
    }
    pushUndoState();
    m_image = result;
    m_redoStates.clear();
    update();
    emit viewChanged();
    emit annotationsChanged();
}

void AnnotationCanvas::setPreviewImage(const QImage& image)
{
    if (image.isNull()) return;
    if (!m_previewActive) {
        m_beforePreview = {m_image, m_annotations};
        m_previewActive = true;
    }
    m_image = image;
    update();
    emit viewChanged();
}

void AnnotationCanvas::commitPreviewImage(const QImage& finalImage)
{
    if (m_previewActive) {
        m_undoStates.append(m_beforePreview);
        m_previewActive = false;
        m_redoStates.clear();
    }
    if (!finalImage.isNull()) {
        m_image = finalImage;
    }
    m_fitMode = true;
    update();
    emit viewChanged();
    emit annotationsChanged();
}

void AnnotationCanvas::cancelPreviewImage()
{
    if (!m_previewActive) return;
    m_image = m_beforePreview.image;
    m_annotations = m_beforePreview.annotations;
    m_previewActive = false;
    update();
    emit viewChanged();
}

bool AnnotationCanvas::hasAnnotations() const
{
    return !m_annotations.isEmpty();
}

void AnnotationCanvas::clearAnnotations()
{
    if (m_annotations.isEmpty()) {
        return;
    }
    pushUndoState();
    m_annotations.clear();
    m_redoStates.clear();
    emitChanged();
}

AnnotationTool AnnotationCanvas::tool() const
{
    return m_tool;
}

void AnnotationCanvas::setTool(AnnotationTool tool)
{
    if (m_tool == tool) {
        return;
    }
    cancelDrawing();
    m_tool = tool;
    switch (tool) {
    case AnnotationTool::Select:
        setCursor(Qt::ArrowCursor);
        break;
    case AnnotationTool::Text:
        setCursor(Qt::IBeamCursor);
        break;
    case AnnotationTool::Pixelate:
    case AnnotationTool::Blur:
    case AnnotationTool::Crop:
    case AnnotationTool::Pen:
    case AnnotationTool::Highlighter:
    case AnnotationTool::Line:
    case AnnotationTool::Arrow:
    case AnnotationTool::Rectangle:
    case AnnotationTool::Ellipse:
    case AnnotationTool::Marker:
        setCursor(Qt::CrossCursor);
        break;
    }
}

QColor AnnotationCanvas::color() const
{
    return m_color;
}

void AnnotationCanvas::setColor(const QColor& color)
{
    if (color.isValid()) {
        m_color = color;
    }
}

int AnnotationCanvas::strokeWidth() const
{
    return m_strokeWidth;
}

void AnnotationCanvas::setStrokeWidth(int width)
{
    m_strokeWidth = std::clamp(width, 1, 40);
}

bool AnnotationCanvas::fillShapes() const
{
    return m_fillShapes;
}

void AnnotationCanvas::setFillShapes(bool fill)
{
    m_fillShapes = fill;
}

bool AnnotationCanvas::canUndo() const
{
    return !m_undoStates.isEmpty();
}

bool AnnotationCanvas::canRedo() const
{
    return !m_redoStates.isEmpty();
}

void AnnotationCanvas::undo()
{
    if (m_undoStates.isEmpty()) {
        return;
    }
    cancelDrawing();
    m_redoStates.append({m_image, m_annotations});
    const CanvasState state = m_undoStates.takeLast();
    const QSize previousSize = m_image.size();
    m_image = state.image;
    m_annotations = state.annotations;
    if (m_image.size() != previousSize) {
        m_fitMode = true;
    }
    emitChanged();
    emit viewChanged();
}

void AnnotationCanvas::redo()
{
    if (m_redoStates.isEmpty()) {
        return;
    }
    cancelDrawing();
    m_undoStates.append({m_image, m_annotations});
    const CanvasState state = m_redoStates.takeLast();
    const QSize previousSize = m_image.size();
    m_image = state.image;
    m_annotations = state.annotations;
    if (m_image.size() != previousSize) {
        m_fitMode = true;
    }
    emitChanged();
    emit viewChanged();
}

void AnnotationCanvas::fitToView()
{
    m_fitMode = true;
    update();
    emit viewChanged();
}

void AnnotationCanvas::zoomIn()
{
    zoomAt(QPointF(width() / 2.0, height() / 2.0), 1.25);
}

void AnnotationCanvas::zoomOut()
{
    zoomAt(QPointF(width() / 2.0, height() / 2.0), 0.8);
}

QString AnnotationCanvas::zoomDescription() const
{
    return QStringLiteral("%1%").arg(qRound(viewScale() * 100.0));
}

void AnnotationCanvas::setBackdropColors(const QColor& backdropColor, const QColor& imageBorderColor)
{
    if (backdropColor.isValid()) {
        m_backdropColor = backdropColor;
    }
    if (imageBorderColor.isValid()) {
        m_imageBorderColor = imageBorderColor;
    }
    update();
}

void AnnotationCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), m_backdropColor);

    if (m_image.isNull()) {
        painter.setPen(QColor(QStringLiteral("#9aa0a6")));
        painter.drawText(rect(), Qt::AlignCenter, I18n::text("editor.nothingLoaded"));
        return;
    }

    const double scale = viewScale();
    const QPointF origin = viewOrigin();
    const QRectF target(origin, QSizeF(m_image.width() * scale, m_image.height() * scale));

    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(target, m_image);
    painter.setRenderHint(QPainter::Antialiasing, true);

    painter.save();
    painter.translate(origin);
    painter.scale(scale, scale);
    painter.setClipRect(imageRectangle());

    for (const Annotation& annotation : m_annotations) {
        AnnotationRenderer::paintAnnotation(painter, annotation);
    }
    paintCurrentPreview(painter);
    painter.restore();

    painter.setPen(QPen(m_imageBorderColor, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(target.adjusted(-0.5, -0.5, 0.5, 0.5));
}

void AnnotationCanvas::mousePressEvent(QMouseEvent* event)
{
    if (m_image.isNull()) {
        return;
    }

    if (event->button() == Qt::MiddleButton) {
        startExplicitZoomIfNeeded();
        m_panning = true;
        m_panLastWidget = event->position();
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    if (event->button() == Qt::RightButton) {
        cancelDrawing();
        return;
    }

    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    const QPointF imagePoint = widgetToImage(event->position());
    if (!imageRectangle().contains(imagePoint)) {
        return;
    }

    setFocus();
    m_drawing = true;
    m_dragStartImage = clampToImage(imagePoint);
    m_dragCurrentImage = m_dragStartImage;
    m_freehandPoints.clear();

    if (m_tool == AnnotationTool::Text) {
        m_drawing = false;
        addTextAnnotation(imagePoint);
        return;
    }

    if (m_tool == AnnotationTool::Select) {
        return;
    }

    if (m_tool == AnnotationTool::Marker) {
        m_drawing = false;
        Annotation marker = makeAnnotation(AnnotationTool::Marker, {clampToImage(imagePoint)});
        marker.markerNumber = AnnotationRenderer::nextMarkerNumber(m_annotations);
        addAnnotation(std::move(marker));
        return;
    }

    if (m_tool == AnnotationTool::Pen || m_tool == AnnotationTool::Highlighter) {
        m_freehandPoints.append(m_dragStartImage);
    }

    update();
}

void AnnotationCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (m_panning) {
        const QPointF delta = event->position() - m_panLastWidget;
        m_panLastWidget = event->position();
        m_origin += delta;
        update();
        emit viewChanged();
        return;
    }

    if (!m_drawing) {
        return;
    }

    const QPointF imagePoint = clampToImage(widgetToImage(event->position()));
    m_dragCurrentImage = imagePoint;
    if ((m_tool == AnnotationTool::Pen || m_tool == AnnotationTool::Highlighter) && !m_freehandPoints.isEmpty()) {
        const QPointF last = m_freehandPoints.constLast();
        if (QLineF(last, imagePoint).length() >= 0.4) {
            m_freehandPoints.append(imagePoint);
        }
    }
    update();
}

void AnnotationCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_panning && event->button() == Qt::MiddleButton) {
        m_panning = false;
        if (m_tool == AnnotationTool::Select) {
            setCursor(Qt::ArrowCursor);
        } else if (m_tool == AnnotationTool::Text) {
            setCursor(Qt::IBeamCursor);
        } else {
            setCursor(Qt::CrossCursor);
        }
        return;
    }

    if (!m_drawing || event->button() != Qt::LeftButton) {
        return;
    }

    m_dragCurrentImage = clampToImage(widgetToImage(event->position()));
    finishDrawing();
}

void AnnotationCanvas::wheelEvent(QWheelEvent* event)
{
    if (m_image.isNull()) {
        return;
    }
    const double direction = event->angleDelta().y() >= 0 ? 1.2 : (1.0 / 1.2);
    zoomAt(event->position(), direction);
    event->accept();
}

void AnnotationCanvas::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        cancelDrawing();
        return;
    }
    QWidget::keyPressEvent(event);
}

void AnnotationCanvas::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_fitMode) {
        update();
        emit viewChanged();
    }
}

double AnnotationCanvas::viewScale() const
{
    if (m_image.isNull()) {
        return 1.0;
    }
    if (m_fitMode) {
        const double availableWidth = std::max(1.0, static_cast<double>(width()));
        const double availableHeight = std::max(1.0, static_cast<double>(height()));
        return std::min(1.0, std::min(availableWidth / m_image.width(), availableHeight / m_image.height()));
    }
    return m_zoom;
}

QPointF AnnotationCanvas::viewOrigin() const
{
    const double scale = viewScale();
    if (m_fitMode) {
        return QPointF((width() - m_image.width() * scale) / 2.0,
                       (height() - m_image.height() * scale) / 2.0);
    }
    return m_origin;
}

QPointF AnnotationCanvas::widgetToImage(const QPointF& widgetPoint) const
{
    const double scale = viewScale();
    if (scale <= 0.0) {
        return QPointF();
    }
    return (widgetPoint - viewOrigin()) / scale;
}

QRectF AnnotationCanvas::imageRectangle() const
{
    return QRectF(0, 0, m_image.width(), m_image.height());
}

QPointF AnnotationCanvas::clampToImage(const QPointF& imagePoint) const
{
    if (m_image.isNull()) {
        return QPointF();
    }
    return QPointF(std::clamp(imagePoint.x(), 0.0, static_cast<double>(m_image.width())),
                   std::clamp(imagePoint.y(), 0.0, static_cast<double>(m_image.height())));
}

void AnnotationCanvas::zoomAt(const QPointF& widgetAnchor, double factor)
{
    if (m_image.isNull()) {
        return;
    }
    startExplicitZoomIfNeeded();
    const double newZoom = std::clamp(m_zoom * factor, 0.05, 8.0);
    const QPointF imagePoint = (widgetAnchor - m_origin) / m_zoom;
    m_zoom = newZoom;
    m_origin = widgetAnchor - imagePoint * m_zoom;
    update();
    emit viewChanged();
}

void AnnotationCanvas::startExplicitZoomIfNeeded()
{
    if (!m_fitMode) {
        return;
    }
    m_zoom = viewScale();
    m_origin = viewOrigin();
    m_fitMode = false;
}

void AnnotationCanvas::finishDrawing()
{
    if (!m_drawing) {
        return;
    }
    m_drawing = false;

    if (m_tool == AnnotationTool::Text) {
        return;
    }

    if (m_tool == AnnotationTool::Crop) {
        const QRect aligned = normalizedRectangle().toAlignedRect().intersected(m_image.rect());
        m_freehandPoints.clear();
        update();
        if (aligned.width() >= 8 && aligned.height() >= 8) {
            emit cropRequested(aligned);
        }
        return;
    }

    Annotation annotation = currentAnnotation();
    if (annotation.tool == AnnotationTool::Marker) {
        return;
    }
    if (annotation.tool == AnnotationTool::Pixelate || annotation.tool == AnnotationTool::Blur) {
        const QRect aligned = normalizedRectangle().toAlignedRect().intersected(m_image.rect());
        if (aligned.width() < 6 || aligned.height() < 6) {
            update();
            return;
        }
        annotation.rectangle = aligned;
        if (annotation.tool == AnnotationTool::Pixelate) {
            AnnotationRenderer::applyPixelation(annotation, m_image);
        } else {
            AnnotationRenderer::applyBlur(annotation, m_image);
        }
        addAnnotation(std::move(annotation));
        return;
    }

    if (annotation.points.size() < 2) {
        if ((annotation.tool == AnnotationTool::Pen || annotation.tool == AnnotationTool::Highlighter)
            && annotation.points.size() == 1) {
            addAnnotation(std::move(annotation));
        } else {
            update();
        }
        return;
    }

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

    addAnnotation(std::move(annotation));
}

void AnnotationCanvas::cancelDrawing()
{
    if (!m_drawing) {
        return;
    }
    m_drawing = false;
    m_freehandPoints.clear();
    update();
}

void AnnotationCanvas::addTextAnnotation(const QPointF& imagePoint)
{
    bool accepted = false;
    const QString text = QInputDialog::getMultiLineText(this, I18n::text("overlay.addText"),
                                                        I18n::text("overlay.textPrompt"), QString(), &accepted);
    if (!accepted || text.trimmed().isEmpty()) {
        return;
    }

    Annotation annotation = makeAnnotation(AnnotationTool::Text, {clampToImage(imagePoint)});
    annotation.text = text;
    addAnnotation(std::move(annotation));
}

void AnnotationCanvas::addAnnotation(Annotation annotation)
{
    pushUndoState();
    m_annotations.append(std::move(annotation));
    m_redoStates.clear();
    m_freehandPoints.clear();
    emitChanged();
}

void AnnotationCanvas::pushUndoState()
{
    m_undoStates.append({m_image, m_annotations});
    if (m_undoStates.size() > 80) {
        m_undoStates.remove(0);
    }
    while (m_undoStates.size() > 1) {
        QSet<qint64> countedKeys;
        qint64 totalBytes = 0;
        for (const CanvasState& state : m_undoStates) {
            if (!state.image.isNull()) {
                const qint64 imageKey = state.image.cacheKey();
                if (!countedKeys.contains(imageKey)) {
                    countedKeys.insert(imageKey);
                    totalBytes += state.image.sizeInBytes();
                }
            }
            for (const Annotation& annotation : state.annotations) {
                if (!annotation.effectPatch.isNull()) {
                    const qint64 patchKey = annotation.effectPatch.cacheKey();
                    if (!countedKeys.contains(patchKey)) {
                        countedKeys.insert(patchKey);
                        totalBytes += annotation.effectPatch.sizeInBytes();
                    }
                }
            }
        }
        if (totalBytes <= kMaxCanvasUndoBytes) {
            break;
        }
        m_undoStates.remove(0);
    }
}

void AnnotationCanvas::emitChanged()
{
    update();
    emit annotationsChanged();
}

Annotation AnnotationCanvas::currentAnnotation() const
{
    const QVector<QPointF> points = (m_tool == AnnotationTool::Pen || m_tool == AnnotationTool::Highlighter)
        ? m_freehandPoints
        : QVector<QPointF>{m_dragStartImage, m_dragCurrentImage};
    return makeAnnotation(m_tool, points);
}

Annotation AnnotationCanvas::makeAnnotation(AnnotationTool tool, const QVector<QPointF>& points) const
{
    return AnnotationRenderer::createAnnotation({tool, m_color, m_strokeWidth, m_fillShapes}, points);
}

void AnnotationCanvas::translateAnnotations(const QPoint& offset)
{
    for (Annotation& annotation : m_annotations) {
        AnnotationRenderer::translateAnnotation(annotation, QPointF(offset));
    }
}

QRectF AnnotationCanvas::normalizedRectangle() const
{
    return QRectF(m_dragStartImage, m_dragCurrentImage).normalized();
}

void AnnotationCanvas::paintCurrentPreview(QPainter& painter) const
{
    if (!m_drawing) {
        return;
    }

    Annotation preview = currentAnnotation();
    preview.color.setAlpha(200);
    if (m_tool == AnnotationTool::Pixelate || m_tool == AnnotationTool::Blur
        || m_tool == AnnotationTool::Crop) {
        QPen pen(preview.color);
        pen.setWidth(1);
        pen.setStyle(Qt::DashLine);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(normalizedRectangle());
        return;
    }
    AnnotationRenderer::paintAnnotation(painter, preview);
}
