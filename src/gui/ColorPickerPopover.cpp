#include "gui/ColorPickerPopover.h"
#include "core/I18n.h"
#include "gui/OverlayToolbar.h"

#include <QConicalGradient>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kSquareWidth = 184;
constexpr int kSquareHeight = 132;
constexpr int kHueBarWidth = 14;
constexpr int kMargin = 14;
constexpr int kContentWidth = kSquareWidth + 10 + kHueBarWidth;
constexpr int kWidgetWidth = kContentWidth + 2 * kMargin;
constexpr int kAlphaBarHeight = 12;
constexpr int kSwatchSize = 20;
constexpr int kSwatchGap = 8;
constexpr int kHexEditHeight = 26;

} // namespace

ColorPickerPopover::ColorPickerPopover(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("colorPickerPopover"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedWidth(kWidgetWidth);
    setFixedHeight(kSquareHeight + 2 * 10 + kAlphaBarHeight + 12 + kHexEditHeight + 12 + kSwatchSize + 2 * kMargin - 8);
    buildWidgets();
    setColor(m_color);
    hide();
}

void ColorPickerPopover::buildWidgets()
{
    m_hexEdit = new QLineEdit(this);
    m_hexEdit->setObjectName(QStringLiteral("colorPickerHexInput"));
    m_hexEdit->setMaxLength(9);
    m_hexEdit->setAlignment(Qt::AlignCenter);
    m_hexEdit->setFont(QFont(QStringLiteral("monospace"), 9));
    m_hexEdit->setStyleSheet(QStringLiteral(
        "QLineEdit { background: rgba(255,255,255,18); color: #f3f4f6; border: 1px solid rgba(255,255,255,40);"
        " border-radius: 6px; padding: 2px 4px; }"
        "QLineEdit:focus { border: 1px solid #93c5fd; }"));
    m_hexEdit->setToolTip(I18n::text("colorPicker.hexTip"));
    connect(m_hexEdit, &QLineEdit::editingFinished, this, &ColorPickerPopover::applyHexInput);

    // Apply button so users can commit and close in one click when desired.
    auto* doneButton = new QPushButton(I18n::text("common.ok"), this);
    doneButton->setObjectName(QStringLiteral("colorPickerDoneButton"));
    doneButton->setCursor(Qt::PointingHandCursor);
    doneButton->setFixedSize(52, kHexEditHeight);
    doneButton->setStyleSheet(QStringLiteral(
        "QPushButton { background: #e5e7eb; color: #111827; border: none; border-radius: 6px; font-weight: 600; }"
        "QPushButton:hover { background: #ffffff; }"));
    connect(doneButton, &QPushButton::clicked, this, [this]() {
        applyHexInput();
        emit closeRequested();
    });
}

QColor ColorPickerPopover::selectedColor() const
{
    return m_color;
}

QRect ColorPickerPopover::saturationValueRect() const
{
    return QRect(kMargin, kMargin, kSquareWidth, kSquareHeight);
}

QRect ColorPickerPopover::hueRect() const
{
    return QRect(kMargin + kSquareWidth + 10, kMargin, kHueBarWidth, kSquareHeight);
}

QRect ColorPickerPopover::alphaRect() const
{
    return QRect(kMargin, kMargin + kSquareHeight + 10, kContentWidth - 86 - kSwatchGap * 2, kAlphaBarHeight);
}

QRect ColorPickerPopover::hexFieldRect() const
{
    return QRect(kMargin, kMargin + kSquareHeight + 10 + kAlphaBarHeight + 12, kContentWidth - 60, kHexEditHeight);
}

QVector<QRect> ColorPickerPopover::swatchRects() const
{
    const QVector<QColor> presets = OverlayStyle::presetColors();
    QVector<QRect> rects;
    rects.reserve(presets.size());
    const int startX = kMargin;
    const int startY = alphaRect().top() + kAlphaBarHeight + 12 + kHexEditHeight + 12;
    for (int index = 0; index < presets.size(); ++index) {
        rects.append(QRect(startX + index * (kSwatchSize + kSwatchGap), startY, kSwatchSize, kSwatchSize));
    }
    return rects;
}

QRect ColorPickerPopover::applyButtonRect() const
{
    const QRect hex = hexFieldRect();
    return QRect(hex.right() + 10, hex.top(), 52, kHexEditHeight);
}

void ColorPickerPopover::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    m_hexEdit->setGeometry(hexFieldRect());
    for (QWidget* child : findChildren<QWidget*>()) {
        if (child->objectName() == QStringLiteral("colorPickerDoneButton")) {
            child->setGeometry(applyButtonRect());
        }
    }
}

QColor ColorPickerPopover::colorFromHsvAlpha(int alpha) const
{
    return QColor::fromHsvF(qBound(0.0, static_cast<double>(m_hue) / 360.0, 1.0), m_saturation, m_value, alpha / 255.0);
}

void ColorPickerPopover::setColor(const QColor& color)
{
    if (!color.isValid()) {
        return;
    }
    m_color = color;
    const double newHue = color.hueF() < 0 ? static_cast<double>(m_hue) / 360.0 : color.hueF();
    if (color.hsvSaturationF() > 0.001) {
        m_hue = qRound(newHue * 360.0) % 360;
        m_saturation = color.hsvSaturationF();
        m_value = color.valueF();
    }
    m_alpha = color.alpha();
    m_hexEdit->blockSignals(true);
    m_hexEdit->setText(m_color.name(QColor::HexRgb).toUpper());
    m_hexEdit->blockSignals(false);
    update();
}

void ColorPickerPopover::updateColorFromPoint(const QPoint& point)
{
    if (m_dragTarget == DragTarget::SaturationValue) {
        const QRect rect = saturationValueRect();
        m_saturation = std::clamp((point.x() - rect.left()) / static_cast<double>(rect.width()), 0.0, 1.0);
        m_value = std::clamp(1.0 - (point.y() - rect.top()) / static_cast<double>(rect.height()), 0.0, 1.0);
    } else if (m_dragTarget == DragTarget::Hue) {
        const QRect rect = hueRect();
        m_hue = qBound(0, qRound((point.y() - rect.top()) * 359.0 / rect.height()), 359);
    } else if (m_dragTarget == DragTarget::Alpha) {
        const QRect rect = alphaRect();
        m_alpha = qBound(0, qRound((point.x() - rect.left()) * 255.0 / rect.width()), 255);
    } else {
        return;
    }
    emitColorChange();
}

void ColorPickerPopover::emitColorChange()
{
    m_color = colorFromHsvAlpha(m_alpha);
    m_hexEdit->blockSignals(true);
    m_hexEdit->setText(m_color.name(QColor::HexRgb).toUpper());
    m_hexEdit->blockSignals(false);
    update();
    emit colorChanged(m_color);
}

void ColorPickerPopover::applyHexInput()
{
    QString text = m_hexEdit->text().trimmed();
    if (!text.startsWith(QLatin1Char('#'))) {
        text.prepend(QLatin1Char('#'));
    }
    static const QRegularExpression hexPattern(QStringLiteral("^#([0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})$"));
    if (!hexPattern.match(text).hasMatch()) {
        m_hexEdit->setText(m_color.name(QColor::HexRgb).toUpper());
        return;
    }
    QColor parsed(text);
    if (parsed.isValid()) {
        setColor(parsed);
        emit colorChanged(m_color);
    }
}

void ColorPickerPopover::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QPoint pos = event->pos();
    if (saturationValueRect().contains(pos)) {
        m_dragTarget = DragTarget::SaturationValue;
        updateColorFromPoint(pos);
        return;
    }
    if (hueRect().adjusted(-4, 0, 4, 0).contains(pos)) {
        m_dragTarget = DragTarget::Hue;
        updateColorFromPoint(pos);
        return;
    }
    if (alphaRect().adjusted(-4, -4, 4, 4).contains(pos)) {
        m_dragTarget = DragTarget::Alpha;
        updateColorFromPoint(pos);
        return;
    }
    const QVector<QColor> presets = OverlayStyle::presetColors();
    const QVector<QRect> rects = swatchRects();
    for (int index = 0; index < rects.size(); ++index) {
        if (rects.at(index).adjusted(-2, -2, 2, 2).contains(pos)) {
            setColor(presets.at(index));
            emit colorChanged(m_color);
            emit closeRequested();
            return;
        }
    }
    m_dragTarget = DragTarget::None;
}

void ColorPickerPopover::mouseMoveEvent(QMouseEvent* event)
{
    if (event->buttons().testFlag(Qt::LeftButton) && m_dragTarget != DragTarget::None) {
        updateColorFromPoint(event->pos());
    }
}

void ColorPickerPopover::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragTarget = DragTarget::None;
    }
}

void ColorPickerPopover::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    OverlayStyle::paintFloatingPill(painter, QRectF(rect()), 12.0, true);

    // Saturation / Value square
    const QRect sv = saturationValueRect();
    painter.save();
    painter.setClipRect(sv);
    QColor baseHue = QColor::fromHsv(m_hue, 255, 255);
    painter.fillRect(sv, baseHue);
    QLinearGradient whiteGradient(sv.topLeft(), QPoint(sv.right(), sv.top()));
    whiteGradient.setColorAt(0.0, QColor(255, 255, 255, 255));
    whiteGradient.setColorAt(1.0, QColor(255, 255, 255, 0));
    painter.fillRect(sv, whiteGradient);
    QLinearGradient blackGradient(sv.topLeft(), QPoint(sv.left(), sv.bottom()));
    blackGradient.setColorAt(0.0, QColor(0, 0, 0, 0));
    blackGradient.setColorAt(1.0, QColor(0, 0, 0, 255));
    painter.fillRect(sv, blackGradient);
    painter.restore();

    painter.setPen(QPen(QColor(255, 255, 255, 60), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(sv).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);

    const QPointF marker(qBound(static_cast<double>(sv.left()), sv.left() + m_saturation * sv.width(), static_cast<double>(sv.right())),
                         qBound(static_cast<double>(sv.top()), sv.top() + (1.0 - m_value) * sv.height(), static_cast<double>(sv.bottom())));
    painter.setPen(QPen(Qt::white, 2.0));
    painter.setBrush(m_color);
    painter.drawEllipse(marker, 5.0, 5.0);

    // Hue bar
    const QRect hr = hueRect();
    QLinearGradient hueGradient(hr.topLeft(), hr.bottomLeft());
    for (int step = 0; step <= 6; ++step) {
        hueGradient.setColorAt(step / 6.0, QColor::fromHsv(step * 60, 255, 255));
    }
    painter.setBrush(hueGradient);
    painter.drawRoundedRect(hr, 4.0, 4.0);
    const int hueY = hr.top() + qRound(m_hue * hr.height() / 359.0);
    painter.setPen(QPen(Qt::white, 2.0));
    painter.drawLine(QPointF(hr.left() - 2, hueY), QPointF(hr.right() + 2, hueY));

    // Alpha checkerboard + gradient
    const QRect ar = alphaRect();
    painter.save();
    painter.setClipRect(ar.adjusted(0, 0, 0, 0));
    for (int x = ar.left(); x < ar.right(); x += 6) {
        for (int y = ar.top(); y < ar.bottom(); y += 6) {
            const bool even = ((x - ar.left()) / 6 + (y - ar.top()) / 6) % 2 == 0;
            painter.fillRect(x, y, 6, 6, even ? QColor(190, 194, 204) : QColor(115, 120, 132));
        }
    }
    QLinearGradient alphaGradient(ar.left(), 0, ar.right(), 0);
    QColor solid = m_color;
    solid.setAlpha(255);
    solid.setAlpha(0);
    QColor opaque = m_color;
    opaque.setAlpha(255);
    alphaGradient.setColorAt(0.0, solid);
    alphaGradient.setColorAt(1.0, opaque);
    painter.fillRect(ar, alphaGradient);
    painter.restore();

    const int alphaX = ar.left() + qRound(m_alpha * ar.width() / 255.0);
    painter.setPen(QPen(Qt::white, 2.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QPointF(alphaX, ar.center().y()), 5.0, 5.0);

    // Preset swatches
    const QVector<QColor> presets = OverlayStyle::presetColors();
    const QVector<QRect> rects = swatchRects();
    for (int index = 0; index < rects.size() && index < presets.size(); ++index) {
        const QRect sw = rects.at(index);
        const bool matches = presets.at(index).red() == m_color.red()
            && presets.at(index).green() == m_color.green()
            && presets.at(index).blue() == m_color.blue()
            && m_alpha >= 255;
        if (matches) {
            painter.setPen(QPen(Qt::white, 2.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF(sw.center().x(), sw.center().y()), sw.width() / 2.0 - 0.5, sw.height() / 2.0 - 0.5);
        } else {
            painter.setPen(QPen(QColor(0, 0, 0, 90), 1.0));
        }
        painter.setBrush(presets.at(index));
        painter.drawEllipse(QPointF(sw.center().x(), sw.center().y()), sw.width() / 2.0 - (matches ? 3.0 : 1.5), sw.height() / 2.0 - (matches ? 3.0 : 1.5));
    }
}
