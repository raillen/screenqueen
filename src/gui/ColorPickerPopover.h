#pragma once

#include <QColor>
#include <QWidget>
#include <QVector>

class QLineEdit;

class ColorPickerPopover : public QWidget {
    Q_OBJECT

public:
    explicit ColorPickerPopover(QWidget* parent = nullptr);

    QColor selectedColor() const;
    void setColor(const QColor& color);

signals:
    void colorChanged(const QColor& color);
    void closeRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    enum class DragTarget { None, SaturationValue, Hue, Alpha, Swatch };

    QRect saturationValueRect() const;
    QRect hueRect() const;
    QRect alphaRect() const;
    QRect hexFieldRect() const;
    QVector<QRect> swatchRects() const;
    QRect applyButtonRect() const;

    void updateColorFromPoint(const QPoint& point);
    void applyHexInput();
    QColor colorFromHsvAlpha(int alpha) const;
    void emitColorChange();
    void buildWidgets();

    QColor m_color { QStringLiteral("#f97316") };
    int m_hue = 20;
    double m_saturation = 0.87;
    double m_value = 0.96;
    int m_alpha = 255;

    DragTarget m_dragTarget = DragTarget::None;
    QLineEdit* m_hexEdit = nullptr;
};
