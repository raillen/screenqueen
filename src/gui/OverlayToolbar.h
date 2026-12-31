#pragma once

#include "gui/AnnotationDocument.h"

#include <QColor>
#include <QPair>
#include <QVector>
#include <QWidget>

class QHBoxLayout;
class QPainter;
class QPushButton;
class QVBoxLayout;

enum class OverlayIconKind {
    ViewfinderBlue,
    Close,
    SelectPointer,
    Crop,
    Pixelate,
    FullScreen,
    Pen,
    Highlighter,
    Arrow,
    Line,
    Rectangle,
    Ellipse,
    Text,
    Blur,
    Marker,
    Undo,
    Redo,
    Clear,
    Copy,
    Save,
    Capture,
};

namespace OverlayStyle {

void paintFloatingPill(QPainter& painter, const QRectF& rectangle, double radius, bool elevated = true);
void paintDropShadow(QPainter& painter, const QRectF& rectangle, double radius, int layers = 6);
void paintVectorIcon(QPainter& painter, const QRectF& rectangle, OverlayIconKind kind, const QColor& color);
QVector<QColor> presetColors();

} // namespace OverlayStyle

class TopHintBar : public QWidget {
    Q_OBJECT

public:
    explicit TopHintBar(QWidget* parent = nullptr);

    QSize sizeHint() const override;

signals:
    void closeRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
};

class ToolOptionsPopover : public QWidget {
    Q_OBJECT

public:
    explicit ToolOptionsPopover(QWidget* parent = nullptr);

    void configure(AnnotationTool activeTool, int strokeWidth, bool fillShapes);

signals:
    void toolSelected(AnnotationTool tool);
    void strokeWidthSelected(int width);
    void fillShapesToggled(bool filled);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void rebuildControls();

    AnnotationTool m_activeTool = AnnotationTool::Pen;
    int m_strokeWidth = 4;
    bool m_fillShapes = false;
};

class FloatingToolbar : public QWidget {
    Q_OBJECT

public:
    explicit FloatingToolbar(QWidget* parent = nullptr);

    void setActiveTool(AnnotationTool tool);
    void setActiveColor(const QColor& color);
    void setUndoEnabled(bool enabled);
    void setRedoEnabled(bool enabled);
    void setHasAnnotations(bool hasAnnotations);
    void setFullScreenSelected(bool fullScreenSelected);
    void setCompact(bool compact);
    bool isCompact() const;
    int fullWidth() const;
    QRect toolButtonGeometryInToolbar(AnnotationTool tool) const;
    QRect customColorButtonGeometryInToolbar() const;

signals:
    void toolSelected(AnnotationTool tool);
    void toolOptionsRequested(AnnotationTool tool);
    void fullScreenToggleRequested();
    void colorSelected(const QColor& color);
    void customColorRequested();
    void undoRequested();
    void redoRequested();
    void clearRequested();
    void copyRequested();
    void saveRequested(bool saveAs);
    void editRequested();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct ToolButtonEntry {
        AnnotationTool tool = AnnotationTool::Pen;
        QPushButton* button = nullptr;
    };

    QPushButton* createIconButton(const QString& objectName, OverlayIconKind iconKind,
                                  const QString& toolTip, int size = 30);
    QPushButton* createActionButton(const QString& objectName, OverlayIconKind iconKind,
                                    const QString& text, const QString& toolTip, bool primary);
    void applyLayout();
    void updateVisualStates();

    AnnotationTool m_activeTool = AnnotationTool::Pen;
    QColor m_activeColor { QStringLiteral("#f97316") };
    bool m_undoEnabled = false;
    bool m_redoEnabled = false;
    bool m_hasAnnotations = false;
    bool m_fullScreenSelected = false;
    bool m_compact = false;
    int m_fullWidth = 0;

    QWidget* m_toolsGroup = nullptr;
    QWidget* m_secondaryGroup = nullptr;
    QWidget* m_singleRowContainer = nullptr;
    QWidget* m_singleRowDivider = nullptr;
    QVBoxLayout* m_rootLayout = nullptr;
    QHBoxLayout* m_singleRowLayout = nullptr;

    QVector<ToolButtonEntry> m_toolButtons;
    QPushButton* m_fullScreenButton = nullptr;
    QPushButton* m_customColorButton = nullptr;
    QVector<QPair<QColor, QPushButton*>> m_colorButtons;
    QPushButton* m_undoButton = nullptr;
    QPushButton* m_redoButton = nullptr;
    QPushButton* m_clearButton = nullptr;
    QPushButton* m_copyButton = nullptr;
    QPushButton* m_saveButton = nullptr;
    QPushButton* m_editButton = nullptr;
};
