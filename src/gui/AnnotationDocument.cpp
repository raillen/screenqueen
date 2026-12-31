#include "gui/AnnotationDocument.h"

#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kHighlighterAlpha = 100;

double distanceToSegment(const QPointF& point, const QPointF& segmentStart, const QPointF& segmentEnd)
{
    const QPointF delta = segmentEnd - segmentStart;
    const double lengthSquared = delta.x() * delta.x() + delta.y() * delta.y();
    if (lengthSquared <= 0.0001) {
        return QLineF(point, segmentStart).length();
    }
    const double projection = std::clamp(
        ((point.x() - segmentStart.x()) * delta.x() + (point.y() - segmentStart.y()) * delta.y()) / lengthSquared,
        0.0, 1.0);
    const QPointF closest = segmentStart + delta * projection;
    return QLineF(point, closest).length();
}

double markerRadiusForStroke(double strokeWidth)
{
    return std::max(12.0, strokeWidth * 3.5);
}

QImage boxBlurPasses(const QImage& source, int downscaleFactor)
{
    const int factor = std::max(4, downscaleFactor);
    const int smallWidth = std::max(1, source.width() / factor);
    const int smallHeight = std::max(1, source.height() / factor);
    const QImage passOne = source
                               .scaled(smallWidth, smallHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                               .scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int midWidth = std::max(1, source.width() / std::max(2, factor / 2));
    const int midHeight = std::max(1, source.height() / std::max(2, factor / 2));
    return passOne
        .scaled(midWidth, midHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

bool hitTestEllipseBorder(const QRectF& rectangle, const QPointF& point, double threshold, bool filled)
{
    const double radiusX = rectangle.width() / 2.0;
    const double radiusY = rectangle.height() / 2.0;
    if (radiusX < 1.0 || radiusY < 1.0) {
        return false;
    }
    const QPointF delta = point - rectangle.center();
    const double innerX = std::max(0.5, radiusX - threshold);
    const double innerY = std::max(0.5, radiusY - threshold);
    const double outerX = radiusX + threshold;
    const double outerY = radiusY + threshold;
    const double outerDistance = (delta.x() * delta.x()) / (outerX * outerX)
        + (delta.y() * delta.y()) / (outerY * outerY);
    if (outerDistance > 1.0) {
        return false;
    }
    if (filled) {
        return true;
    }
    const double innerDistance = (delta.x() * delta.x()) / (innerX * innerX)
        + (delta.y() * delta.y()) / (innerY * innerY);
    return innerDistance >= 1.0;
}

} // namespace

namespace AnnotationRenderer {

int textPixelSize(double strokeWidth)
{
    return static_cast<int>(std::max(16.0, strokeWidth * 4.5));
}

QFont annotationTextFont(double strokeWidth)
{
    QFont font(QStringLiteral("sans-serif"));
    font.setPixelSize(textPixelSize(strokeWidth));
    font.setWeight(QFont::DemiBold);
    return font;
}

Annotation createAnnotation(const AnnotationStyle& style, const QVector<QPointF>& points)
{
    Annotation annotation;
    annotation.tool = style.tool;
    annotation.color = style.color;
    annotation.strokeWidth = style.strokeWidth;
    annotation.points = points;
    annotation.filled = style.filled;
    if (style.tool == AnnotationTool::Highlighter) {
        annotation.color.setAlpha(kHighlighterAlpha);
        annotation.strokeWidth = style.strokeWidth * 4.0;
    }
    return annotation;
}

QRectF annotationBounds(const Annotation& annotation)
{
    if (annotation.tool == AnnotationTool::Pixelate || annotation.tool == AnnotationTool::Blur) {
        return annotation.rectangle.normalized();
    }
    if (annotation.points.isEmpty()) {
        return QRectF();
    }

    if (annotation.tool == AnnotationTool::Text) {
        const QFont font = annotationTextFont(annotation.strokeWidth);
        const QFontMetricsF metrics(font);
        const QStringList lines = annotation.text.split(QLatin1Char('\n'));
        double maxWidth = 0.0;
        for (const QString& line : lines) {
            maxWidth = std::max(maxWidth, metrics.horizontalAdvance(line));
        }
        const double totalHeight = metrics.lineSpacing() * static_cast<double>(std::max<qsizetype>(1, lines.size()));
        const QPointF origin = annotation.points.first();
        return QRectF(origin.x(), origin.y(), maxWidth + 4.0, totalHeight + 4.0);
    }

    if (annotation.tool == AnnotationTool::Marker) {
        const double radius = markerRadiusForStroke(annotation.strokeWidth);
        const QPointF center = annotation.points.first();
        return QRectF(center.x() - radius, center.y() - radius, radius * 2.0, radius * 2.0);
    }

    double minX = annotation.points.first().x();
    double maxX = minX;
    double minY = annotation.points.first().y();
    double maxY = minY;
    for (const QPointF& point : annotation.points) {
        minX = std::min(minX, point.x());
        maxX = std::max(maxX, point.x());
        minY = std::min(minY, point.y());
        maxY = std::max(maxY, point.y());
    }
    const double padding = std::max(6.0, annotation.strokeWidth);
    return QRectF(minX, minY, maxX - minX, maxY - minY).adjusted(-padding, -padding, padding, padding);
}

void applyPixelation(Annotation& annotation, const QImage& sourceImage, int blockSize)
{
    const QRect source = annotation.rectangle.toAlignedRect().intersected(sourceImage.rect());
    if (source.width() < 6 || source.height() < 6) {
        annotation.effectPatch = QImage();
        return;
    }

    const int safeBlockSize = std::max(4, blockSize);
    const int smallWidth = std::max(1, source.width() / safeBlockSize);
    const int smallHeight = std::max(1, source.height() / safeBlockSize);
    annotation.effectPatch = sourceImage.copy(source)
                                 .scaled(smallWidth, smallHeight, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                                 .scaled(source.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    annotation.rectangle = QRectF(source);
}

void applyBlur(Annotation& annotation, const QImage& sourceImage, int strength)
{
    const QRect source = annotation.rectangle.toAlignedRect().intersected(sourceImage.rect());
    if (source.width() < 6 || source.height() < 6) {
        annotation.effectPatch = QImage();
        return;
    }

    const QImage original = sourceImage.copy(source);
    annotation.effectPatch = boxBlurPasses(original, strength);
    annotation.rectangle = QRectF(source);
}

void refreshEffectPatch(Annotation& annotation, const QImage& sourceImage)
{
    if (sourceImage.isNull()) {
        return;
    }
    if (annotation.tool == AnnotationTool::Pixelate) {
        applyPixelation(annotation, sourceImage);
    } else if (annotation.tool == AnnotationTool::Blur) {
        applyBlur(annotation, sourceImage);
    }
}

void paintAnnotation(QPainter& painter, const Annotation& annotation)
{
    if (annotation.tool == AnnotationTool::Pixelate || annotation.tool == AnnotationTool::Blur) {
        if (!annotation.effectPatch.isNull()) {
            painter.drawImage(annotation.rectangle.topLeft(), annotation.effectPatch);
        } else {
            QPen pen(annotation.color);
            pen.setWidth(1);
            pen.setStyle(Qt::DashLine);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(annotation.rectangle);
        }
        return;
    }

    if (annotation.points.isEmpty()) {
        return;
    }

    painter.save();
    QPen pen(annotation.color);
    pen.setWidthF(annotation.strokeWidth);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (annotation.tool) {
    case AnnotationTool::Pen:
    case AnnotationTool::Highlighter: {
        if (annotation.points.size() == 1) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(annotation.color);
            painter.drawEllipse(annotation.points.first(), annotation.strokeWidth / 2.0, annotation.strokeWidth / 2.0);
            break;
        }
        QPainterPath path;
        path.moveTo(annotation.points.first());
        for (int index = 1; index < annotation.points.size(); ++index) {
            path.lineTo(annotation.points.at(index));
        }
        painter.drawPath(path);
        break;
    }
    case AnnotationTool::Line:
        painter.drawLine(annotation.points.first(), annotation.points.last());
        break;
    case AnnotationTool::Arrow: {
        const QPointF start = annotation.points.first();
        const QPointF end = annotation.points.last();
        const double angle = std::atan2(end.y() - start.y(), end.x() - start.x());
        const double headLength = std::max(14.0, annotation.strokeWidth * 4.2);
        const double wingSpread = headLength * 0.44;
        const QPointF back(std::cos(angle), std::sin(angle));
        const QPointF perpendicular(-std::sin(angle), std::cos(angle));
        const QPointF leftWing = end - back * headLength + perpendicular * wingSpread;
        const QPointF rightWing = end - back * headLength - perpendicular * wingSpread;

        // Open chevron head matches clean modern screenshot annotations
        painter.drawLine(start, end);
        painter.drawLine(end, leftWing);
        painter.drawLine(end, rightWing);
        break;
    }
    case AnnotationTool::Rectangle: {
        const QRectF rectangle(annotation.points.first(), annotation.points.last());
        if (annotation.filled) {
            painter.setBrush(annotation.color);
        }
        painter.drawRoundedRect(rectangle.normalized(), 2.0, 2.0);
        break;
    }
    case AnnotationTool::Ellipse: {
        const QRectF rectangle(annotation.points.first(), annotation.points.last());
        if (annotation.filled) {
            painter.setBrush(annotation.color);
        }
        painter.drawEllipse(rectangle.normalized());
        break;
    }
    case AnnotationTool::Text: {
        const QFont font = annotationTextFont(annotation.strokeWidth);
        painter.setFont(font);
        const QStringList lines = annotation.text.split(QLatin1Char('\n'));
        const QFontMetricsF metrics(font);
        const double lineHeight = metrics.lineSpacing();
        const QPointF origin = annotation.points.first();
        painter.setPen(QColor(0, 0, 0, 155));
        for (int index = 0; index < lines.size(); ++index) {
            const QPointF position(origin.x() + 1.0,
                                   origin.y() + metrics.ascent() + lineHeight * static_cast<double>(index) + 1.5);
            painter.drawText(position, lines.at(index));
        }
        painter.setPen(annotation.color);
        for (int index = 0; index < lines.size(); ++index) {
            const QPointF position(origin.x(),
                                   origin.y() + metrics.ascent() + lineHeight * static_cast<double>(index));
            painter.drawText(position, lines.at(index));
        }
        break;
    }
    case AnnotationTool::Marker: {
        const QPointF center = annotation.points.first();
        const double radius = markerRadiusForStroke(annotation.strokeWidth);
        painter.setPen(QPen(QColor(0, 0, 0, 90), 1.5));
        painter.setBrush(annotation.color);
        painter.drawEllipse(center.x() - radius, center.y() - radius + 1.0, radius * 2.0, radius * 2.0);

        painter.setPen(QPen(Qt::white, std::max(1.5, annotation.strokeWidth * 0.4)));
        painter.setBrush(annotation.color);
        painter.drawEllipse(center, radius, radius);

        const QString label = QString::number(annotation.markerNumber);
        const double scaleFactor = (label.size() >= 3) ? 0.78 : ((label.size() == 2) ? 0.96 : 1.15);
        QFont font(QStringLiteral("sans-serif"));
        font.setPixelSize(std::max(8, static_cast<int>(radius * scaleFactor)));
        font.setWeight(QFont::Bold);
        painter.setFont(font);
        const bool isLightBackground = annotation.color.lightnessF() > 0.72;
        painter.setPen(isLightBackground ? QColor(QStringLiteral("#111827")) : Qt::white);
        painter.drawText(QRectF(center.x() - radius, center.y() - radius, radius * 2.0, radius * 2.0),
                         Qt::AlignCenter, label);
        break;
    }
    case AnnotationTool::Select:
    case AnnotationTool::Pixelate:
    case AnnotationTool::Blur:
    case AnnotationTool::Crop:
        break;
    }

    painter.restore();
}

void translateAnnotation(Annotation& annotation, const QPointF& offset)
{
    for (QPointF& point : annotation.points) {
        point += offset;
    }
    if (!annotation.rectangle.isNull()) {
        annotation.rectangle.translate(offset);
    }
}

QImage renderFlattened(const QImage& baseImage, const QVector<Annotation>& annotations, const QRect& cropRectangle)
{
    if (baseImage.isNull()) {
        return QImage();
    }

    const QRect targetRect = cropRectangle.isValid()
        ? cropRectangle.normalized().intersected(baseImage.rect())
        : baseImage.rect();
    if (targetRect.width() < 1 || targetRect.height() < 1) {
        return QImage();
    }

    QImage result(targetRect.size(), QImage::Format_ARGB32);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.translate(-targetRect.topLeft());
    painter.drawImage(0, 0, baseImage);
    for (const Annotation& annotation : annotations) {
        paintAnnotation(painter, annotation);
    }
    painter.end();
    return result;
}

int hitTestAnnotation(const QVector<Annotation>& annotations, const QPointF& imagePoint, double tolerance)
{
    for (int index = annotations.size() - 1; index >= 0; --index) {
        const Annotation& annotation = annotations.at(index);
        const double threshold = std::max(tolerance, annotation.strokeWidth * 0.8 + 4.0);

        switch (annotation.tool) {
        case AnnotationTool::Pixelate:
        case AnnotationTool::Blur:
        case AnnotationTool::Text:
        case AnnotationTool::Marker:
            if (annotationBounds(annotation).adjusted(-4.0, -4.0, 4.0, 4.0).contains(imagePoint)) {
                return index;
            }
            break;
        case AnnotationTool::Pen:
        case AnnotationTool::Highlighter:
            if (annotation.points.size() == 1) {
                if (QLineF(imagePoint, annotation.points.first()).length() <= threshold) {
                    return index;
                }
            } else {
                for (int segment = 1; segment < annotation.points.size(); ++segment) {
                    if (distanceToSegment(imagePoint, annotation.points.at(segment - 1),
                                          annotation.points.at(segment)) <= threshold) {
                        return index;
                    }
                }
            }
            break;
        case AnnotationTool::Line:
        case AnnotationTool::Arrow:
            if (annotation.points.size() >= 2
                && distanceToSegment(imagePoint, annotation.points.first(), annotation.points.last()) <= threshold) {
                return index;
            }
            break;
        case AnnotationTool::Rectangle: {
            if (annotation.points.size() < 2) {
                break;
            }
            const QRectF rect = QRectF(annotation.points.first(), annotation.points.last()).normalized();
            if (annotation.filled && rect.contains(imagePoint)) {
                return index;
            }
            const bool onOuter = rect.adjusted(-threshold, -threshold, threshold, threshold).contains(imagePoint);
            const bool inInner = rect.adjusted(threshold, threshold, -threshold, -threshold).contains(imagePoint);
            if (onOuter && !inInner) {
                return index;
            }
            break;
        }
        case AnnotationTool::Ellipse: {
            if (annotation.points.size() < 2) {
                break;
            }
            const QRectF rect = QRectF(annotation.points.first(), annotation.points.last()).normalized();
            if (hitTestEllipseBorder(rect, imagePoint, threshold, annotation.filled)) {
                return index;
            }
            break;
        }
        case AnnotationTool::Select:
        case AnnotationTool::Crop:
            break;
        }
    }
    return -1;
}

int nextMarkerNumber(const QVector<Annotation>& annotations)
{
    int highest = 0;
    for (const Annotation& existing : annotations) {
        if (existing.tool == AnnotationTool::Marker) {
            highest = std::max(highest, existing.markerNumber);
        }
    }
    return highest + 1;
}

} // namespace AnnotationRenderer
