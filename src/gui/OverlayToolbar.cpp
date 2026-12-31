#include "gui/OverlayToolbar.h"

#include <QConicalGradient>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {

constexpr int kTopBarHeight = 40;
constexpr int kBottomBarSingleHeight = 46;
constexpr int kBottomBarCompactHeight = 82;
constexpr int kIconButtonSize = 30;
constexpr int kSwatchButtonSize = 22;

bool isSameToolGroup(AnnotationTool left, AnnotationTool right)
{
    auto canonical = [](AnnotationTool tool) {
        if (tool == AnnotationTool::Line) {
            return AnnotationTool::Arrow;
        }
        if (tool == AnnotationTool::Ellipse) {
            return AnnotationTool::Rectangle;
        }
        return tool;
    };
    return canonical(left) == canonical(right);
}

class VectorIconButton : public QPushButton {
public:
    VectorIconButton(OverlayIconKind kind, QWidget* parent = nullptr)
        : QPushButton(parent)
        , m_kind(kind)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFlat(true);
    }

    void setIconKind(OverlayIconKind kind)
    {
        if (m_kind == kind) {
            return;
        }
        m_kind = kind;
        update();
    }

    void setHighlighted(bool highlighted)
    {
        if (m_highlighted == highlighted) {
            return;
        }
        m_highlighted = highlighted;
        update();
    }

    void setAccentWhenHighlighted(bool accent)
    {
        m_accentWhenHighlighted = accent;
        update();
    }

    void setRightClickCallback(std::function<void()> callback)
    {
        m_rightClickCallback = std::move(callback);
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

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::RightButton && m_rightClickCallback) {
            if (rect().contains(event->position().toPoint())) {
                m_rightClickCallback();
            }
            event->accept();
            return;
        }
        QPushButton::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (m_highlighted && !m_accentWhenHighlighted) {
            painter.setPen(QPen(QColor(255, 255, 255, 56), 1.0));
            painter.setBrush(QColor(255, 255, 255, 36));
            painter.drawRoundedRect(bounds, 8.0, 8.0);
        } else if (m_hovered && isEnabled()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 20));
            painter.drawRoundedRect(bounds, 8.0, 8.0);
        }

        QColor iconColor = m_highlighted
            ? QColor(QStringLiteral("#ffffff"))
            : (m_hovered ? QColor(QStringLiteral("#f1f5f9")) : QColor(QStringLiteral("#cbd5e1")));
        if (m_accentWhenHighlighted && m_highlighted) {
            iconColor = QColor(QStringLiteral("#60a5fa"));
        }
        if (!isEnabled()) {
            iconColor.setAlpha(120);
        }
        const double inset = (std::min(width(), height()) - 17.0) / 2.0;
        const QRectF iconRect = QRectF(inset, inset, width() - inset * 2.0, height() - inset * 2.0);
        OverlayStyle::paintVectorIcon(painter, iconRect, m_kind, iconColor);
    }

private:
    OverlayIconKind m_kind;
    bool m_highlighted = false;
    bool m_accentWhenHighlighted = false;
    bool m_hovered = false;
    std::function<void()> m_rightClickCallback;
};

class ColorSwatchButton : public QPushButton {
public:
    ColorSwatchButton(const QColor& color, bool isRainbow, QWidget* parent = nullptr)
        : QPushButton(parent)
        , m_color(color)
        , m_isRainbow(isRainbow)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(kSwatchButtonSize, kSwatchButtonSize);
    }

    void setSelected(bool selected)
    {
        if (m_selected == selected) {
            return;
        }
        m_selected = selected;
        update();
    }

    void setPreviewColor(const QColor& color)
    {
        m_color = color;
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

        const QPointF center(width() / 2.0, height() / 2.0);
        if (m_isRainbow) {
            const double outerRadius = 8.5;
            QConicalGradient gradient(center, 90.0);
            gradient.setColorAt(0.00, QColor(QStringLiteral("#ef4444")));
            gradient.setColorAt(0.17, QColor(QStringLiteral("#f59e0b")));
            gradient.setColorAt(0.33, QColor(QStringLiteral("#eab308")));
            gradient.setColorAt(0.50, QColor(QStringLiteral("#22c55e")));
            gradient.setColorAt(0.67, QColor(QStringLiteral("#3b82f6")));
            gradient.setColorAt(0.83, QColor(QStringLiteral("#a855f7")));
            gradient.setColorAt(1.00, QColor(QStringLiteral("#ef4444")));
            if (m_selected) {
                painter.setPen(QPen(QColor(255, 255, 255, 220), 1.4));
                painter.setBrush(Qt::NoBrush);
                painter.drawEllipse(center, outerRadius + 2.2, outerRadius + 2.2);
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(gradient);
            painter.drawEllipse(center, outerRadius, outerRadius);
            painter.setBrush(m_selected ? m_color : QColor(QStringLiteral("#22262e")));
            painter.drawEllipse(center, 4.2, 4.2);
            return;
        }

        const double radius = m_hovered ? 7.6 : 6.8;
        if (m_selected) {
            painter.setPen(QPen(QColor(255, 255, 255, 230), 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(center, radius + 2.5, radius + 2.5);
        }
        painter.setPen(QPen(QColor(0, 0, 0, 75), 0.7));
        painter.setBrush(m_color);
        painter.drawEllipse(center, radius, radius);
    }

private:
    QColor m_color;
    bool m_isRainbow = false;
    bool m_selected = false;
    bool m_hovered = false;
};

class PillActionButton : public QPushButton {
public:
    PillActionButton(OverlayIconKind iconKind, const QString& text, bool primary, QWidget* parent = nullptr)
        : QPushButton(text, parent)
        , m_iconKind(iconKind)
        , m_primary(primary)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        QFont font = this->font();
        font.setPixelSize(12);
        font.setWeight(primary ? QFont::DemiBold : QFont::Medium);
        setFont(font);
        const QFontMetrics metrics(font);
        const int horizontalPadding = primary ? 11 : 9;
        const int contentWidth = 14 + 5 + metrics.horizontalAdvance(text) + horizontalPadding * 2;
        setFixedSize(contentWidth, 30);
    }

    void setShiftClickCallback(std::function<void()> callback)
    {
        m_shiftClickCallback = std::move(callback);
    }

    void setRightClickCallback(std::function<void()> callback)
    {
        m_rightClickCallback = std::move(callback);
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

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const bool inside = rect().contains(event->position().toPoint());
        if (event->button() == Qt::RightButton && m_rightClickCallback) {
            if (inside) {
                m_rightClickCallback();
            }
            event->accept();
            return;
        }
        if (event->button() == Qt::LeftButton && isDown() && inside
            && (event->modifiers() & Qt::ShiftModifier) && m_shiftClickCallback) {
            setDown(false);
            m_shiftClickCallback();
            event->accept();
            return;
        }
        QPushButton::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QColor foreground;
        if (m_primary) {
            const QColor background = m_hovered
                ? QColor(QStringLiteral("#ffffff"))
                : (isDown() ? QColor(QStringLiteral("#e2e8f0")) : QColor(QStringLiteral("#f1f5f9")));
            painter.setPen(Qt::NoPen);
            painter.setBrush(background);
            painter.drawRoundedRect(bounds, 8.5, 8.5);
            foreground = QColor(QStringLiteral("#111827"));
        } else {
            const QColor background = m_hovered
                ? QColor(255, 255, 255, 24)
                : (isDown() ? QColor(255, 255, 255, 32) : QColor(255, 255, 255, 10));
            painter.setPen(QPen(QColor(255, 255, 255, m_hovered ? 52 : 30), 1.0));
            painter.setBrush(background);
            painter.drawRoundedRect(bounds, 8.5, 8.5);
            foreground = QColor(QStringLiteral("#f1f5f9"));
        }

        const QFontMetrics metrics(font());
        const int iconSize = 13;
        const int gap = 5;
        const int textWidth = metrics.horizontalAdvance(text());
        const double startX = (width() - (iconSize + gap + textWidth)) / 2.0;
        const QRectF iconRect(startX, (height() - iconSize) / 2.0, iconSize, iconSize);
        OverlayStyle::paintVectorIcon(painter, iconRect, m_iconKind, foreground);

        painter.setFont(font());
        painter.setPen(foreground);
        const QRectF textRect(startX + iconSize + gap, 0.0, textWidth + 2.0, height());
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    OverlayIconKind m_iconKind;
    bool m_primary = false;
    bool m_hovered = false;
    std::function<void()> m_shiftClickCallback;
    std::function<void()> m_rightClickCallback;
};

class VerticalDivider : public QWidget {
public:
    explicit VerticalDivider(int heightPixels, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_heightPixels(heightPixels)
    {
        setFixedSize(7, heightPixels + 8);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const double centerX = width() / 2.0;
        const double topY = (height() - m_heightPixels) / 2.0;
        painter.setPen(QPen(QColor(255, 255, 255, 34), 1.0));
        painter.drawLine(QPointF(centerX, topY), QPointF(centerX, topY + m_heightPixels));
    }

private:
    int m_heightPixels;
};

class OptionPillButton : public QPushButton {
public:
    OptionPillButton(const QString& text, bool selected, QWidget* parent = nullptr)
        : QPushButton(text, parent)
        , m_selected(selected)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        QFont font = this->font();
        font.setPixelSize(11);
        font.setWeight(selected ? QFont::DemiBold : QFont::Normal);
        setFont(font);
        const QFontMetrics metrics(font);
        setFixedSize(metrics.horizontalAdvance(text) + 18, 26);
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
        if (m_selected) {
            painter.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
            painter.setBrush(QColor(255, 255, 255, 38));
        } else {
            painter.setPen(QPen(QColor(255, 255, 255, 20), 1.0));
            painter.setBrush(m_hovered ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 8));
        }
        painter.drawRoundedRect(bounds, 7.0, 7.0);
        painter.setFont(font());
        painter.setPen(m_selected ? Qt::white : QColor(QStringLiteral("#cbd5e1")));
        painter.drawText(rect(), Qt::AlignCenter, text());
    }

private:
    bool m_selected;
    bool m_hovered = false;
};

class StrokeDotButton : public QPushButton {
public:
    StrokeDotButton(int strokeWidth, bool selected, QWidget* parent = nullptr)
        : QPushButton(parent)
        , m_strokeWidth(strokeWidth)
        , m_selected(selected)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(26, 26);
        setToolTip(QStringLiteral("Espessura %1 px").arg(strokeWidth));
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
        if (m_selected) {
            painter.setPen(QPen(QColor(255, 255, 255, 65), 1.0));
            painter.setBrush(QColor(255, 255, 255, 34));
            painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7.0, 7.0);
        } else if (m_hovered) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 18));
            painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7.0, 7.0);
        }
        const double radius = std::clamp(m_strokeWidth * 0.45 + 1.4, 2.2, 7.5);
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_selected ? Qt::white : QColor(QStringLiteral("#cbd5e1")));
        painter.drawEllipse(QPointF(width() / 2.0, height() / 2.0), radius, radius);
    }

private:
    int m_strokeWidth;
    bool m_selected;
    bool m_hovered = false;
};

void drawCornerBrackets(QPainter& painter, const QRectF& rect, double length, double radius)
{
    const double left = rect.left();
    const double right = rect.right();
    const double top = rect.top();
    const double bottom = rect.bottom();
    QPainterPath path;

    path.moveTo(left, top + length);
    path.lineTo(left, top + radius);
    path.quadTo(left, top, left + radius, top);
    path.lineTo(left + length, top);

    path.moveTo(right - length, top);
    path.lineTo(right - radius, top);
    path.quadTo(right, top, right, top + radius);
    path.lineTo(right, top + length);

    path.moveTo(right, bottom - length);
    path.lineTo(right, bottom - radius);
    path.quadTo(right, bottom, right - radius, bottom);
    path.lineTo(right - length, bottom);

    path.moveTo(left + length, bottom);
    path.lineTo(left + radius, bottom);
    path.quadTo(left, bottom, left, bottom - radius);
    path.lineTo(left, bottom - length);

    painter.drawPath(path);
}

} // namespace

namespace OverlayStyle {

void paintDropShadow(QPainter& painter, const QRectF& rectangle, double radius, int layers)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    const int safeLayers = std::max(1, layers);
    for (int layer = safeLayers; layer >= 1; --layer) {
        const double progress = static_cast<double>(layer) / static_cast<double>(safeLayers);
        const double spread = static_cast<double>(layer) * 1.45;
        const double verticalOffset = static_cast<double>(layer) * 0.75;
        const int alpha = std::max(2, qRound(18.0 * (1.0 - progress * 0.72) * (1.0 - progress * 0.72)));
        painter.setBrush(QColor(0, 0, 0, alpha));
        painter.drawRoundedRect(rectangle.adjusted(-spread, -spread + verticalOffset, spread, spread + verticalOffset),
                                radius + spread * 0.65, radius + spread * 0.65);
    }
    painter.restore();
}

void paintFloatingPill(QPainter& painter, const QRectF& rectangle, double radius, bool elevated)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF panel = rectangle.adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient gradient(panel.topLeft(), panel.bottomLeft());
    if (elevated) {
        gradient.setColorAt(0.0, QColor(42, 46, 56, 212));
        gradient.setColorAt(1.0, QColor(24, 27, 34, 224));
    } else {
        gradient.setColorAt(0.0, QColor(30, 34, 42, 210));
        gradient.setColorAt(1.0, QColor(20, 23, 29, 222));
    }

    painter.setPen(QPen(QColor(255, 255, 255, 42), 1.0));
    painter.setBrush(gradient);
    painter.drawRoundedRect(panel, radius, radius);

    painter.setPen(QPen(QColor(255, 255, 255, 28), 1.0));
    painter.drawLine(QPointF(panel.left() + radius, panel.top() + 0.9),
                     QPointF(panel.right() - radius, panel.top() + 0.9));
    painter.restore();
}

void paintVectorIcon(QPainter& painter, const QRectF& rectangle, OverlayIconKind kind, const QColor& color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double unit = std::min(rectangle.width(), rectangle.height()) / 24.0;
    painter.translate(rectangle.center());
    painter.scale(unit, unit);
    painter.translate(-12.0, -12.0);

    const QColor effectiveColor = (kind == OverlayIconKind::ViewfinderBlue && !color.isValid())
        ? QColor(QStringLiteral("#60a5fa"))
        : color;

    QPen pen(effectiveColor, 1.85, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (kind) {
    case OverlayIconKind::ViewfinderBlue:
    case OverlayIconKind::FullScreen:
        drawCornerBrackets(painter, QRectF(3.5, 3.5, 17.0, 17.0), 4.6, 2.2);
        if (kind == OverlayIconKind::ViewfinderBlue) {
            painter.setPen(QPen(effectiveColor, 1.7));
            painter.drawEllipse(QPointF(12.0, 12.0), 3.3, 3.3);
        }
        break;
    case OverlayIconKind::Close:
        painter.drawLine(QPointF(6.5, 6.5), QPointF(17.5, 17.5));
        painter.drawLine(QPointF(17.5, 6.5), QPointF(6.5, 17.5));
        break;
    case OverlayIconKind::SelectPointer: {
        QPolygonF arrow;
        arrow << QPointF(5.5, 4.0)
              << QPointF(19.0, 11.2)
              << QPointF(12.6, 13.0)
              << QPointF(10.8, 19.5);
        painter.drawPolygon(arrow);
        break;
    }
    case OverlayIconKind::Crop:
        painter.drawLine(QPointF(7.0, 3.0), QPointF(7.0, 16.0));
        painter.drawLine(QPointF(7.0, 16.0), QPointF(21.0, 16.0));
        painter.drawLine(QPointF(3.0, 7.0), QPointF(16.0, 7.0));
        painter.drawLine(QPointF(16.0, 7.0), QPointF(16.0, 21.0));
        break;
    case OverlayIconKind::Pixelate: {
        QPen dashed(effectiveColor, 1.85, Qt::CustomDashLine, Qt::RoundCap, Qt::RoundJoin);
        dashed.setDashPattern({2.2, 2.5});
        painter.setPen(dashed);
        painter.drawEllipse(QPointF(12.0, 12.0), 8.2, 8.2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(effectiveColor);
        painter.drawRoundedRect(QRectF(8.3, 8.3, 3.1, 3.1), 0.6, 0.6);
        painter.drawRoundedRect(QRectF(12.6, 12.6, 3.1, 3.1), 0.6, 0.6);
        QColor softColor = effectiveColor;
        softColor.setAlpha(135);
        painter.setBrush(softColor);
        painter.drawRoundedRect(QRectF(12.6, 8.3, 3.1, 3.1), 0.6, 0.6);
        painter.drawRoundedRect(QRectF(8.3, 12.6, 3.1, 3.1), 0.6, 0.6);
        break;
    }
    case OverlayIconKind::Pen: {
        QPainterPath path;
        path.moveTo(4.0, 20.0);
        path.lineTo(8.5, 19.0);
        path.lineTo(19.0, 8.5);
        path.quadTo(20.6, 6.9, 19.0, 5.2);
        path.lineTo(18.8, 5.0);
        path.quadTo(17.1, 3.4, 15.5, 5.0);
        path.lineTo(5.0, 15.5);
        path.closeSubpath();
        painter.drawPath(path);
        painter.drawLine(QPointF(13.5, 7.0), QPointF(17.0, 10.5));
        break;
    }
    case OverlayIconKind::Highlighter: {
        QPainterPath body;
        body.moveTo(9.0, 11.5);
        body.lineTo(15.2, 5.3);
        body.lineTo(19.2, 9.3);
        body.lineTo(13.0, 15.5);
        body.closeSubpath();
        painter.drawPath(body);
        painter.drawLine(QPointF(6.0, 14.5), QPointF(10.0, 18.5));
        painter.drawLine(QPointF(9.0, 11.5), QPointF(6.0, 14.5));
        painter.drawLine(QPointF(13.0, 15.5), QPointF(10.0, 18.5));
        painter.drawLine(QPointF(4.5, 19.5), QPointF(9.5, 19.5));
        break;
    }
    case OverlayIconKind::Arrow:
        painter.drawLine(QPointF(5.5, 18.5), QPointF(18.5, 5.5));
        painter.drawLine(QPointF(11.0, 5.5), QPointF(18.5, 5.5));
        painter.drawLine(QPointF(18.5, 5.5), QPointF(18.5, 13.0));
        break;
    case OverlayIconKind::Line:
        painter.drawLine(QPointF(5.0, 19.0), QPointF(19.0, 5.0));
        break;
    case OverlayIconKind::Rectangle:
        painter.drawRoundedRect(QRectF(4.5, 5.5, 15.0, 13.0), 2.2, 2.2);
        break;
    case OverlayIconKind::Ellipse:
        painter.drawEllipse(QRectF(4.0, 5.5, 16.0, 13.0));
        break;
    case OverlayIconKind::Text:
        painter.drawLine(QPointF(5.5, 6.0), QPointF(18.5, 6.0));
        painter.drawLine(QPointF(5.5, 6.0), QPointF(5.5, 8.2));
        painter.drawLine(QPointF(18.5, 6.0), QPointF(18.5, 8.2));
        painter.drawLine(QPointF(12.0, 6.0), QPointF(12.0, 18.5));
        painter.drawLine(QPointF(9.0, 18.5), QPointF(15.0, 18.5));
        break;
    case OverlayIconKind::Blur: {
        QPainterPath drop;
        drop.moveTo(12.0, 3.8);
        drop.cubicTo(12.0, 3.8, 18.5, 10.6, 18.5, 14.5);
        drop.cubicTo(18.5, 18.3, 15.6, 20.8, 12.0, 20.8);
        drop.cubicTo(8.4, 20.8, 5.5, 18.3, 5.5, 14.5);
        drop.cubicTo(5.5, 10.6, 12.0, 3.8, 12.0, 3.8);
        painter.drawPath(drop);
        painter.drawArc(QRectF(8.8, 11.4, 6.4, 6.4), -90 * 16, 80 * 16);
        break;
    }
    case OverlayIconKind::Marker: {
        painter.drawEllipse(QPointF(12.0, 12.0), 8.5, 8.5);
        QFont font(QStringLiteral("sans-serif"));
        font.setPixelSize(11);
        font.setWeight(QFont::DemiBold);
        painter.setFont(font);
        painter.drawText(QRectF(3.5, 3.5, 17.0, 17.0), Qt::AlignCenter, QStringLiteral("1"));
        break;
    }
    case OverlayIconKind::Undo: {
        QPainterPath arc;
        arc.moveTo(9.0, 7.5);
        arc.lineTo(5.0, 11.0);
        arc.lineTo(9.0, 14.5);
        painter.drawPath(arc);
        QPainterPath curve;
        curve.moveTo(5.5, 11.0);
        curve.lineTo(13.5, 11.0);
        curve.cubicTo(17.5, 11.0, 19.0, 13.0, 19.0, 16.0);
        curve.cubicTo(19.0, 18.0, 17.5, 19.0, 16.0, 19.0);
        painter.drawPath(curve);
        break;
    }
    case OverlayIconKind::Redo: {
        QPainterPath arc;
        arc.moveTo(15.0, 7.5);
        arc.lineTo(19.0, 11.0);
        arc.lineTo(15.0, 14.5);
        painter.drawPath(arc);
        QPainterPath curve;
        curve.moveTo(18.5, 11.0);
        curve.lineTo(10.5, 11.0);
        curve.cubicTo(6.5, 11.0, 5.0, 13.0, 5.0, 16.0);
        curve.cubicTo(5.0, 18.0, 6.5, 19.0, 8.0, 19.0);
        painter.drawPath(curve);
        break;
    }
    case OverlayIconKind::Clear: {
        QPainterPath eraser;
        eraser.moveTo(7.0, 19.0);
        eraser.lineTo(16.0, 19.0);
        eraser.moveTo(5.5, 14.5);
        eraser.lineTo(13.5, 6.5);
        eraser.lineTo(18.5, 11.5);
        eraser.lineTo(11.0, 19.0);
        eraser.lineTo(7.0, 19.0);
        eraser.closeSubpath();
        painter.drawPath(eraser);
        break;
    }
    case OverlayIconKind::Copy:
        painter.drawRoundedRect(QRectF(9.0, 9.0, 10.5, 10.5), 2.0, 2.0);
        painter.drawLine(QPointF(5.5, 15.0), QPointF(5.5, 6.5));
        painter.drawLine(QPointF(5.5, 6.5), QPointF(14.5, 6.5));
        break;
    case OverlayIconKind::Save:
        painter.drawLine(QPointF(12.0, 4.5), QPointF(12.0, 15.0));
        painter.drawLine(QPointF(7.8, 11.0), QPointF(12.0, 15.2));
        painter.drawLine(QPointF(16.2, 11.0), QPointF(12.0, 15.2));
        painter.drawLine(QPointF(5.0, 18.8), QPointF(19.0, 18.8));
        break;
    case OverlayIconKind::Capture:
        painter.drawEllipse(QPointF(12.0, 12.0), 8.5, 8.5);
        painter.drawEllipse(QPointF(12.0, 12.0), 3.2, 3.2);
        painter.drawLine(QPointF(12.0, 3.5), QPointF(14.5, 9.4));
        painter.drawLine(QPointF(19.4, 7.8), QPointF(14.8, 11.2));
        painter.drawLine(QPointF(18.5, 17.5), QPointF(12.4, 15.2));
        painter.drawLine(QPointF(11.8, 20.5), QPointF(9.4, 14.6));
        painter.drawLine(QPointF(4.6, 16.2), QPointF(9.2, 12.8));
        painter.drawLine(QPointF(5.5, 6.5), QPointF(11.6, 8.8));
        break;
    }

    painter.restore();
}

QVector<QColor> presetColors()
{
    return {
        QColor(QStringLiteral("#3b82f6")),
        QColor(QStringLiteral("#f97316")),
        QColor(QStringLiteral("#a855f7")),
        QColor(QStringLiteral("#22c55e")),
        QColor(QStringLiteral("#ffffff")),
    };
}

} // namespace OverlayStyle

TopHintBar::TopHintBar(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setObjectName(QStringLiteral("topHintBar"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 6, 8, 6);
    layout->setSpacing(10);

    class IconWidget : public QWidget {
    public:
        explicit IconWidget(QWidget* parent) : QWidget(parent) { setFixedSize(18, 18); }
    protected:
        void paintEvent(QPaintEvent*) override {
            QPainter painter(this);
            OverlayStyle::paintVectorIcon(painter, QRectF(rect()), OverlayIconKind::ViewfinderBlue,
                                          QColor(QStringLiteral("#60a5fa")));
        }
    };
    layout->addWidget(new IconWidget(this));

    auto* titleLabel = new QLabel(QStringLiteral("Captura de Tela"), this);
    QFont titleFont = titleLabel->font();
    titleFont.setPixelSize(13);
    titleFont.setWeight(QFont::DemiBold);
    titleLabel->setFont(titleFont);
    titleLabel->setStyleSheet(QStringLiteral("color: #f3f4f6; background: transparent;"));
    layout->addWidget(titleLabel);

    layout->addWidget(new VerticalDivider(15, this));

    auto* escapeBadge = new QLabel(QStringLiteral("Esc"), this);
    QFont keyFont = escapeBadge->font();
    keyFont.setPixelSize(11);
    keyFont.setWeight(QFont::Medium);
    escapeBadge->setFont(keyFont);
    escapeBadge->setAlignment(Qt::AlignCenter);
    escapeBadge->setFixedHeight(22);
    escapeBadge->setStyleSheet(QStringLiteral(
        "color: #f3f4f6;"
        "background: rgba(255, 255, 255, 16);"
        "border: 1px solid rgba(255, 255, 255, 42);"
        "border-radius: 5px;"
        "padding: 0px 6px;"));
    layout->addWidget(escapeBadge, 0, Qt::AlignVCenter);

    auto* cancelLabel = new QLabel(QStringLiteral("para cancelar"), this);
    QFont cancelFont = cancelLabel->font();
    cancelFont.setPixelSize(12);
    cancelLabel->setFont(cancelFont);
    cancelLabel->setStyleSheet(QStringLiteral("color: #cbd5e1; background: transparent;"));
    layout->addWidget(cancelLabel);

    layout->addWidget(new VerticalDivider(15, this));

    auto* closeButton = new VectorIconButton(OverlayIconKind::Close, this);
    closeButton->setObjectName(QStringLiteral("overlayCloseButton"));
    closeButton->setFixedSize(26, 26);
    closeButton->setToolTip(QStringLiteral("Cancelar captura (Esc)"));
    connect(closeButton, &QPushButton::clicked, this, &TopHintBar::closeRequested);
    layout->addWidget(closeButton);

    setFixedHeight(kTopBarHeight);
    adjustSize();
}

QSize TopHintBar::sizeHint() const
{
    return QSize(QWidget::sizeHint().width(), kTopBarHeight);
}

void TopHintBar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    OverlayStyle::paintFloatingPill(painter, QRectF(rect()), 11.0, false);
}

ToolOptionsPopover::ToolOptionsPopover(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setObjectName(QStringLiteral("toolOptionsPopover"));
    auto* horizontalLayout = new QHBoxLayout(this);
    horizontalLayout->setContentsMargins(10, 6, 10, 6);
    horizontalLayout->setSpacing(6);
    hide();
}

void ToolOptionsPopover::configure(AnnotationTool activeTool, int strokeWidth, bool fillShapes)
{
    m_activeTool = activeTool;
    m_strokeWidth = strokeWidth;
    m_fillShapes = fillShapes;
    rebuildControls();
    adjustSize();
}

void ToolOptionsPopover::rebuildControls()
{
    auto* horizontalLayout = qobject_cast<QHBoxLayout*>(layout());
    while (QLayoutItem* item = horizontalLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }

    if (m_activeTool == AnnotationTool::Arrow || m_activeTool == AnnotationTool::Line) {
        auto* arrowButton = new OptionPillButton(QStringLiteral("Seta"), m_activeTool == AnnotationTool::Arrow, this);
        auto* lineButton = new OptionPillButton(QStringLiteral("Linha"), m_activeTool == AnnotationTool::Line, this);
        connect(arrowButton, &QPushButton::clicked, this, [this]() { emit toolSelected(AnnotationTool::Arrow); });
        connect(lineButton, &QPushButton::clicked, this, [this]() { emit toolSelected(AnnotationTool::Line); });
        horizontalLayout->addWidget(arrowButton);
        horizontalLayout->addWidget(lineButton);
        horizontalLayout->addWidget(new VerticalDivider(14, this));
    } else if (m_activeTool == AnnotationTool::Rectangle || m_activeTool == AnnotationTool::Ellipse) {
        auto* rectangleButton = new OptionPillButton(QStringLiteral("Retângulo"),
                                                     m_activeTool == AnnotationTool::Rectangle, this);
        auto* ellipseButton = new OptionPillButton(QStringLiteral("Elipse"),
                                                   m_activeTool == AnnotationTool::Ellipse, this);
        auto* fillButton = new OptionPillButton(QStringLiteral("Preencher"), m_fillShapes, this);
        fillButton->setObjectName(QStringLiteral("popoverFillButton"));
        connect(rectangleButton, &QPushButton::clicked, this, [this]() { emit toolSelected(AnnotationTool::Rectangle); });
        connect(ellipseButton, &QPushButton::clicked, this, [this]() { emit toolSelected(AnnotationTool::Ellipse); });
        connect(fillButton, &QPushButton::clicked, this, [this]() { emit fillShapesToggled(!m_fillShapes); });
        horizontalLayout->addWidget(rectangleButton);
        horizontalLayout->addWidget(ellipseButton);
        horizontalLayout->addWidget(fillButton);
        horizontalLayout->addWidget(new VerticalDivider(14, this));
    } else if (m_activeTool == AnnotationTool::Blur || m_activeTool == AnnotationTool::Pixelate) {
        auto* blurButton = new OptionPillButton(QStringLiteral("Desfoque"),
                                                m_activeTool == AnnotationTool::Blur, this);
        auto* pixelateButton = new OptionPillButton(QStringLiteral("Pixelação"),
                                                    m_activeTool == AnnotationTool::Pixelate, this);
        connect(blurButton, &QPushButton::clicked, this, [this]() { emit toolSelected(AnnotationTool::Blur); });
        connect(pixelateButton, &QPushButton::clicked, this, [this]() { emit toolSelected(AnnotationTool::Pixelate); });
        horizontalLayout->addWidget(blurButton);
        horizontalLayout->addWidget(pixelateButton);
        return;
    }

    const int widths[] = {2, 4, 6, 10, 16};
    for (int width : widths) {
        auto* dot = new StrokeDotButton(width, width == m_strokeWidth, this);
        connect(dot, &QPushButton::clicked, this, [this, width]() { emit strokeWidthSelected(width); });
        horizontalLayout->addWidget(dot);
    }
}

void ToolOptionsPopover::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    OverlayStyle::paintFloatingPill(painter, QRectF(rect()), 10.0, true);
}

FloatingToolbar::FloatingToolbar(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setObjectName(QStringLiteral("floatingToolbar"));

    m_toolsGroup = new QWidget(this);
    auto* toolsLayout = new QHBoxLayout(m_toolsGroup);
    toolsLayout->setContentsMargins(0, 0, 0, 0);
    toolsLayout->setSpacing(2);

    auto registerToolButton = [this, toolsLayout](const QString& objectName, AnnotationTool tool,
                                                  OverlayIconKind iconKind, const QString& toolTip) {
        QPushButton* button = createIconButton(objectName, iconKind, toolTip, kIconButtonSize);
        auto* vectorButton = static_cast<VectorIconButton*>(button);
        connect(button, &QPushButton::clicked, this, [this, tool]() {
            if (isSameToolGroup(m_activeTool, tool)
                && tool != AnnotationTool::Select && tool != AnnotationTool::Crop) {
                emit toolOptionsRequested(m_activeTool);
                return;
            }
            emit toolSelected(tool);
        });
        vectorButton->setRightClickCallback([this, tool]() {
            if (tool == AnnotationTool::Select || tool == AnnotationTool::Crop) {
                return;
            }
            const AnnotationTool targetTool = isSameToolGroup(m_activeTool, tool) ? m_activeTool : tool;
            emit toolOptionsRequested(targetTool);
        });
        m_toolButtons.append({tool, button});
        toolsLayout->addWidget(button);
        return button;
    };

    registerToolButton(QStringLiteral("toolSelectButton"), AnnotationTool::Select,
                       OverlayIconKind::SelectPointer, QStringLiteral("Selecionar e mover (V)"));
    registerToolButton(QStringLiteral("toolCropButton"), AnnotationTool::Crop,
                       OverlayIconKind::Crop, QStringLiteral("Redefinir área de captura (C)"));
    registerToolButton(QStringLiteral("toolPixelateButton"), AnnotationTool::Pixelate,
                       OverlayIconKind::Pixelate, QStringLiteral("Pixelação (borrão visual) (X)"));

    m_fullScreenButton = createIconButton(QStringLiteral("toolFullScreenButton"),
                                          OverlayIconKind::FullScreen,
                                          QStringLiteral("Alternar tela inteira (F)"), kIconButtonSize);
    static_cast<VectorIconButton*>(m_fullScreenButton)->setAccentWhenHighlighted(true);
    connect(m_fullScreenButton, &QPushButton::clicked, this, &FloatingToolbar::fullScreenToggleRequested);
    toolsLayout->addWidget(m_fullScreenButton);

    toolsLayout->addWidget(new VerticalDivider(22, m_toolsGroup));

    registerToolButton(QStringLiteral("toolPenButton"), AnnotationTool::Pen,
                       OverlayIconKind::Pen, QStringLiteral("Caneta (P) · Clique novamente para espessura"));
    registerToolButton(QStringLiteral("toolHighlighterButton"), AnnotationTool::Highlighter,
                       OverlayIconKind::Highlighter, QStringLiteral("Marca-texto (H) · Clique novamente para espessura"));
    registerToolButton(QStringLiteral("toolArrowButton"), AnnotationTool::Arrow,
                       OverlayIconKind::Arrow, QStringLiteral("Seta (A) / Linha (L) · Clique novamente para opções"));
    registerToolButton(QStringLiteral("toolRectangleButton"), AnnotationTool::Rectangle,
                       OverlayIconKind::Rectangle, QStringLiteral("Retângulo (R) / Elipse (E) · Clique novamente para opções"));
    registerToolButton(QStringLiteral("toolTextButton"), AnnotationTool::Text,
                       OverlayIconKind::Text, QStringLiteral("Texto (T) · Clique novamente para tamanho"));
    registerToolButton(QStringLiteral("toolBlurButton"), AnnotationTool::Blur,
                       OverlayIconKind::Blur, QStringLiteral("Desfoque (borrão visual) (B) · Clique novamente para opções"));
    registerToolButton(QStringLiteral("toolMarkerButton"), AnnotationTool::Marker,
                       OverlayIconKind::Marker, QStringLiteral("Marcador numerado (M)"));

    m_secondaryGroup = new QWidget(this);
    auto* secondaryLayout = new QHBoxLayout(m_secondaryGroup);
    secondaryLayout->setContentsMargins(0, 0, 0, 0);
    secondaryLayout->setSpacing(2);

    auto* rainbow = new ColorSwatchButton(m_activeColor, true, m_secondaryGroup);
    rainbow->setObjectName(QStringLiteral("colorCustomButton"));
    rainbow->setToolTip(QStringLiteral("Escolher cor personalizada…"));
    connect(rainbow, &QPushButton::clicked, this, &FloatingToolbar::customColorRequested);
    m_customColorButton = rainbow;
    secondaryLayout->addWidget(rainbow);

    for (const QColor& color : OverlayStyle::presetColors()) {
        auto* swatch = new ColorSwatchButton(color, false, m_secondaryGroup);
        swatch->setObjectName(QStringLiteral("colorSwatch_%1").arg(color.name().mid(1)));
        swatch->setToolTip(color.name().toUpper());
        connect(swatch, &QPushButton::clicked, this, [this, color]() { emit colorSelected(color); });
        m_colorButtons.append({color, swatch});
        secondaryLayout->addWidget(swatch);
    }

    secondaryLayout->addWidget(new VerticalDivider(22, m_secondaryGroup));

    m_undoButton = createIconButton(QStringLiteral("toolbarUndoButton"), OverlayIconKind::Undo,
                                    QStringLiteral("Desfazer (Ctrl+Z)"), kIconButtonSize);
    connect(m_undoButton, &QPushButton::clicked, this, &FloatingToolbar::undoRequested);
    secondaryLayout->addWidget(m_undoButton);

    m_redoButton = createIconButton(QStringLiteral("toolbarRedoButton"), OverlayIconKind::Redo,
                                    QStringLiteral("Refazer (Ctrl+Shift+Z)"), kIconButtonSize);
    connect(m_redoButton, &QPushButton::clicked, this, &FloatingToolbar::redoRequested);
    secondaryLayout->addWidget(m_redoButton);

    m_clearButton = createIconButton(QStringLiteral("toolbarClearButton"), OverlayIconKind::Clear,
                                     QStringLiteral("Limpar anotações (reversível com Ctrl+Z)"), kIconButtonSize);
    connect(m_clearButton, &QPushButton::clicked, this, &FloatingToolbar::clearRequested);
    secondaryLayout->addWidget(m_clearButton);

    secondaryLayout->addWidget(new VerticalDivider(22, m_secondaryGroup));

    m_copyButton = createActionButton(QStringLiteral("toolbarCopyButton"), OverlayIconKind::Copy,
                                      QStringLiteral("Copiar"),
                                      QStringLiteral("Copiar para a área de transferência (Ctrl+C)"), false);
    connect(m_copyButton, &QPushButton::clicked, this, &FloatingToolbar::copyRequested);
    secondaryLayout->addWidget(m_copyButton);

    secondaryLayout->addSpacing(2);
    m_saveButton = createActionButton(QStringLiteral("toolbarSaveButton"), OverlayIconKind::Save,
                                      QStringLiteral("Salvar"),
                                      QStringLiteral("Salvar (Ctrl+S) · Shift+clique ou Ctrl+Shift+S para Salvar como"), false);
    auto* savePill = static_cast<PillActionButton*>(m_saveButton);
    savePill->setShiftClickCallback([this]() { emit saveRequested(true); });
    savePill->setRightClickCallback([this]() { emit saveRequested(true); });
    connect(m_saveButton, &QPushButton::clicked, this, [this]() { emit saveRequested(false); });
    secondaryLayout->addWidget(m_saveButton);

    secondaryLayout->addSpacing(2);
    m_captureButton = createActionButton(QStringLiteral("toolbarCaptureButton"), OverlayIconKind::Capture,
                                         QStringLiteral("Capturar"),
                                         QStringLiteral("Concluir captura (Enter)"), true);
    connect(m_captureButton, &QPushButton::clicked, this, &FloatingToolbar::captureRequested);
    secondaryLayout->addWidget(m_captureButton);

    m_singleRowContainer = new QWidget(this);
    m_singleRowDivider = new VerticalDivider(22, m_singleRowContainer);
    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(8, 7, 8, 7);
    m_rootLayout->setSpacing(4);
    m_singleRowLayout = new QHBoxLayout(m_singleRowContainer);
    m_singleRowLayout->setContentsMargins(0, 0, 0, 0);
    m_singleRowLayout->setSpacing(2);

    applyLayout();
    m_fullWidth = sizeHint().width();
    updateVisualStates();
}

QPushButton* FloatingToolbar::createIconButton(const QString& objectName, OverlayIconKind iconKind,
                                               const QString& toolTip, int size)
{
    auto* button = new VectorIconButton(iconKind, this);
    button->setObjectName(objectName);
    button->setToolTip(toolTip);
    button->setFixedSize(size, size);
    return button;
}

QPushButton* FloatingToolbar::createActionButton(const QString& objectName, OverlayIconKind iconKind,
                                                 const QString& text, const QString& toolTip, bool primary)
{
    auto* button = new PillActionButton(iconKind, text, primary, this);
    button->setObjectName(objectName);
    button->setToolTip(toolTip);
    return button;
}

void FloatingToolbar::applyLayout()
{
    while (QLayoutItem* item = m_singleRowLayout->takeAt(0)) {
        delete item;
    }
    m_rootLayout->removeWidget(m_singleRowContainer);
    m_rootLayout->removeWidget(m_toolsGroup);
    m_rootLayout->removeWidget(m_secondaryGroup);

    if (m_compact) {
        m_singleRowContainer->hide();
        m_rootLayout->addWidget(m_toolsGroup, 0, Qt::AlignHCenter);
        m_rootLayout->addWidget(m_secondaryGroup, 0, Qt::AlignHCenter);
        setFixedHeight(kBottomBarCompactHeight);
    } else {
        m_singleRowLayout->addWidget(m_toolsGroup);
        m_singleRowLayout->addWidget(m_singleRowDivider);
        m_singleRowLayout->addWidget(m_secondaryGroup);
        m_singleRowContainer->show();
        m_rootLayout->addWidget(m_singleRowContainer);
        setFixedHeight(kBottomBarSingleHeight);
    }
    m_toolsGroup->show();
    m_secondaryGroup->show();
    adjustSize();
    update();
}

void FloatingToolbar::setCompact(bool compact)
{
    if (m_compact == compact) {
        return;
    }
    m_compact = compact;
    applyLayout();
}

bool FloatingToolbar::isCompact() const
{
    return m_compact;
}

int FloatingToolbar::fullWidth() const
{
    return m_fullWidth;
}

void FloatingToolbar::setActiveTool(AnnotationTool tool)
{
    m_activeTool = tool;
    updateVisualStates();
}

void FloatingToolbar::setActiveColor(const QColor& color)
{
    if (!color.isValid()) {
        return;
    }
    m_activeColor = color;
    updateVisualStates();
}

void FloatingToolbar::setUndoEnabled(bool enabled)
{
    m_undoEnabled = enabled;
    updateVisualStates();
}

void FloatingToolbar::setRedoEnabled(bool enabled)
{
    m_redoEnabled = enabled;
    updateVisualStates();
}

void FloatingToolbar::setHasAnnotations(bool hasAnnotations)
{
    m_hasAnnotations = hasAnnotations;
    updateVisualStates();
}

void FloatingToolbar::setFullScreenSelected(bool fullScreenSelected)
{
    m_fullScreenSelected = fullScreenSelected;
    updateVisualStates();
}

QRect FloatingToolbar::toolButtonGeometryInToolbar(AnnotationTool tool) const
{
    for (const ToolButtonEntry& entry : m_toolButtons) {
        if (isSameToolGroup(entry.tool, tool)) {
            return QRect(entry.button->mapTo(this, QPoint(0, 0)), entry.button->size());
        }
    }
    return QRect();
}

void FloatingToolbar::updateVisualStates()
{
    for (const ToolButtonEntry& entry : m_toolButtons) {
        auto* vectorButton = static_cast<VectorIconButton*>(entry.button);
        const bool isActive = isSameToolGroup(entry.tool, m_activeTool);
        if (entry.tool == AnnotationTool::Arrow) {
            vectorButton->setIconKind(m_activeTool == AnnotationTool::Line
                                          ? OverlayIconKind::Line
                                          : OverlayIconKind::Arrow);
        } else if (entry.tool == AnnotationTool::Rectangle) {
            vectorButton->setIconKind(m_activeTool == AnnotationTool::Ellipse
                                          ? OverlayIconKind::Ellipse
                                          : OverlayIconKind::Rectangle);
        }
        vectorButton->setHighlighted(isActive);
    }

    if (m_fullScreenButton != nullptr) {
        static_cast<VectorIconButton*>(m_fullScreenButton)->setHighlighted(m_fullScreenSelected);
    }

    bool matchedPreset = false;
    for (const auto& pair : m_colorButtons) {
        const bool isSame = pair.first.rgb() == m_activeColor.rgb();
        matchedPreset = matchedPreset || isSame;
        static_cast<ColorSwatchButton*>(pair.second)->setSelected(isSame);
    }
    if (m_customColorButton != nullptr) {
        auto* customSwatch = static_cast<ColorSwatchButton*>(m_customColorButton);
        customSwatch->setSelected(!matchedPreset);
        customSwatch->setPreviewColor(m_activeColor);
    }

    if (m_undoButton != nullptr) {
        m_undoButton->setEnabled(m_undoEnabled);
    }
    if (m_redoButton != nullptr) {
        m_redoButton->setEnabled(m_redoEnabled);
    }
    if (m_clearButton != nullptr) {
        m_clearButton->setEnabled(m_hasAnnotations);
    }
}

void FloatingToolbar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    OverlayStyle::paintFloatingPill(painter, QRectF(rect()), 14.0, true);
}
