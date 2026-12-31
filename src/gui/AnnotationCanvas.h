#pragma once

#include "gui/AnnotationDocument.h"

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QVector>
#include <QWidget>
#include <functional>

class QKeyEvent;
class QMouseEvent;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;

class AnnotationCanvas : public QWidget {
    Q_OBJECT

public:
    explicit AnnotationCanvas(QWidget* parent = nullptr);

    void setImage(const QImage& image);
    QImage image() const;
    QImage flattenedImage() const;
    void cropToRectangle(const QRect& rectangle);
    void applyImageAdjustment(const std::function<QImage(const QImage&)>& transform);
    void setPreviewImage(const QImage& image);
    void commitPreviewImage(const QImage& finalImage);
    void cancelPreviewImage();

    bool hasAnnotations() const;
    void clearAnnotations();

    AnnotationTool tool() const;
    void setTool(AnnotationTool tool);

    QColor color() const;
    void setColor(const QColor& color);

    int strokeWidth() const;
    void setStrokeWidth(int width);

    bool fillShapes() const;
    void setFillShapes(bool fill);

    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    void fitToView();
    void zoomIn();
    void zoomOut();
    QString zoomDescription() const;
    void setBackdropColors(const QColor& backdropColor, const QColor& imageBorderColor);

signals:
    void annotationsChanged();
    void viewChanged();
    void cropRequested(const QRect& rectangle);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct CanvasState {
        QImage image;
        QVector<Annotation> annotations;
    };

    double viewScale() const;
    QPointF viewOrigin() const;
    QPointF widgetToImage(const QPointF& widgetPoint) const;
    QRectF imageRectangle() const;
    QPointF clampToImage(const QPointF& imagePoint) const;

    void zoomAt(const QPointF& widgetAnchor, double factor);
    void startExplicitZoomIfNeeded();

    void finishDrawing();
    void cancelDrawing();
    void addTextAnnotation(const QPointF& imagePoint);
    void addAnnotation(Annotation annotation);
    void pushUndoState();
    void emitChanged();

    Annotation currentAnnotation() const;
    Annotation makeAnnotation(AnnotationTool tool, const QVector<QPointF>& points) const;
    QRectF normalizedRectangle() const;
    void translateAnnotations(const QPoint& offset);

    void paintCurrentPreview(QPainter& painter) const;

    QImage m_image;
    QVector<Annotation> m_annotations;
    QVector<CanvasState> m_undoStates;
    QVector<CanvasState> m_redoStates;
    CanvasState m_beforePreview;
    bool m_previewActive = false;

    AnnotationTool m_tool = AnnotationTool::Pen;
    QColor m_color { QStringLiteral("#ff3b30") };
    int m_strokeWidth = 4;
    bool m_fillShapes = false;

    bool m_drawing = false;
    QPointF m_dragStartImage;
    QPointF m_dragCurrentImage;
    QVector<QPointF> m_freehandPoints;

    bool m_panning = false;
    QPointF m_panLastWidget;

    bool m_fitMode = true;
    double m_zoom = 1.0;
    QPointF m_origin;
    QColor m_backdropColor { QStringLiteral("#23262d") };
    QColor m_imageBorderColor { QStringLiteral("#4c5261") };
};
