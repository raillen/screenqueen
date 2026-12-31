#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QVector>

class QPainter;

enum class AnnotationTool {
    Select,
    Pen,
    Highlighter,
    Line,
    Arrow,
    Rectangle,
    Ellipse,
    Text,
    Marker,
    Pixelate,
    Blur,
    Crop,
};

struct Annotation {
    AnnotationTool tool = AnnotationTool::Pen;
    QColor color;
    double strokeWidth = 4.0;
    QVector<QPointF> points;
    QString text;
    QImage effectPatch;
    QRectF rectangle;
    int markerNumber = 0;
    bool filled = false;
};

struct AnnotationStyle {
    AnnotationTool tool = AnnotationTool::Pen;
    QColor color;
    int strokeWidth = 4;
    bool filled = false;
};

namespace AnnotationRenderer {

int textPixelSize(double strokeWidth);
QFont annotationTextFont(double strokeWidth);
Annotation createAnnotation(const AnnotationStyle& style, const QVector<QPointF>& points);

QRectF annotationBounds(const Annotation& annotation);
void applyPixelation(Annotation& annotation, const QImage& sourceImage, int blockSize = 12);
void applyBlur(Annotation& annotation, const QImage& sourceImage, int strength = 10);
void refreshEffectPatch(Annotation& annotation, const QImage& sourceImage);
void paintAnnotation(QPainter& painter, const Annotation& annotation);
void translateAnnotation(Annotation& annotation, const QPointF& offset);
QImage renderFlattened(const QImage& baseImage, const QVector<Annotation>& annotations,
                       const QRect& cropRectangle = QRect());
int hitTestAnnotation(const QVector<Annotation>& annotations, const QPointF& imagePoint, double tolerance = 8.0);
int nextMarkerNumber(const QVector<Annotation>& annotations);

} // namespace AnnotationRenderer
