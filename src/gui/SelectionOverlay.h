#pragma once

#include "core/ApplicationSettings.h"
#include "gui/AnnotationDocument.h"

#include <QColor>
#include <QDialog>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <QTimer>
#include <QVector>

#include <functional>

class FloatingToolbar;
class QTextEdit;
class ToolOptionsPopover;
class ColorPickerPopover;
class TopHintBar;

enum class OverlayAction {
    None,
    Cancelled,
    Copied,
    Saved,
    Captured,
};

struct SelectionOverlayOptions {
    ApplicationSettings settings;
    QString suggestedPath;
    QRect initialSelection;
    bool copyAllowed = true;
    bool notifyOnFinish = true;
};

class SelectionOverlay : public QDialog {
    Q_OBJECT

public:
    explicit SelectionOverlay(const QImage& image,
                              const SelectionOverlayOptions& options = SelectionOverlayOptions {},
                              QWidget* parent = nullptr);

    QRect selection() const;
    void setSelection(const QRect& rectangle);
    QImage croppedImage() const;
    QImage croppedAnnotatedImage() const;

    AnnotationTool tool() const;
    void setTool(AnnotationTool tool);
    QColor color() const;
    void setColor(const QColor& color);
    int strokeWidth() const;
    void setStrokeWidth(int width);
    bool fillShapes() const;
    void setFillShapes(bool filled);

    bool hasAnnotations() const;
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();
    void clearAnnotations();
    void toggleFullScreenSelection();

    OverlayAction lastAction() const;
    QString lastSavedPath() const;
    QString lastToastMessage() const;

    void setSaveDialogProvider(std::function<QString(const QString& defaultPath, const QString& preferredFormat)> provider);
    void setSuppressNotifications(bool suppress);
    void setCloseOnAction(bool closeOnAction);

    bool performCopy();
    bool performSave(bool saveAs);
    bool performCapture();
    void requestEditFromSelection();
    void setEditHandler(const std::function<void(const QImage&)>& handler) { m_editHandler = handler; }
    bool saveToPath(const QString& requestedPath, QString* errorMessage = nullptr);

signals:
    void editRequested(const QImage& annotatedImage);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class ResizeHandle {
        None,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left,
    };

    struct HistoryState {
        QRect selection;
        QVector<Annotation> annotations;
    };

    double viewScale() const;
    QPointF viewOrigin() const;
    QPointF widgetToImage(const QPointF& point) const;
    QPointF imageToWidget(const QPointF& point) const;
    QRectF imageToWidgetRect(const QRect& rectangle) const;
    QPointF clampToImage(const QPointF& point) const;
    QPointF clampToSelection(const QPointF& point) const;

    ResizeHandle hitTestHandle(const QPointF& widgetPoint) const;
    QRectF handleRect(ResizeHandle handle, const QRectF& selectedWidgetRect) const;
    Qt::CursorShape cursorForHandle(ResizeHandle handle) const;
    QRect applyHandleResize(const QRect& startSelection, ResizeHandle handle, const QPointF& imagePoint) const;

    void createChrome();
    void precomputeBlurredBackdrop();
    void positionChrome();
    void updateToolbarState();
    void updateCursorForPosition(const QPointF& widgetPoint);
    void showToolOptions(AnnotationTool tool);
    void hideToolOptions();
    void toggleColorPicker();
    void positionColorPicker();
    void showToast(const QString& message, bool isError = false);

    void beginInlineText(const QPointF& imagePoint);
    void updateInlineTextStyle();
    void adjustInlineTextGeometry();
    void commitInlineText();
    void cancelInlineText();

    void pushUndoState();
    void pushUndoSnapshot(const HistoryState& snapshot);
    void pruneUndoStates();
    void cancelCurrentInteraction();
    Annotation buildAnnotation(AnnotationTool tool, const QVector<QPointF>& points) const;
    Annotation currentPreviewAnnotation() const;
    void finishDrawingAnnotation();

    void paintBackdrop(QPainter& painter, const QRectF& selectedWidgetRect) const;
    void paintSelectionChrome(QPainter& painter, const QRectF& selectedWidgetRect) const;
    void paintDimensionBadge(QPainter& painter, const QRectF& selectedWidgetRect) const;
    void paintBackdropBlur(QPainter& painter, const QRectF& widgetRectangle, double radius) const;
    void paintToast(QPainter& painter) const;
    void paintChromeShadows(QPainter& painter) const;

    QString defaultSavePath(bool forceFreshUnique) const;
    QString chooseSavePath();
    void runExternalDialog(const std::function<void()>& dialogAction);
    bool saveAndOptionallyCopy(const QString& requestedPath, OverlayAction action);
    void finishWithAction(OverlayAction action, const QString& savedPath = QString());

    QImage m_image;
    QImage m_blurredBackdrop;
    SelectionOverlayOptions m_options;
    QRect m_selection;
    QRect m_previousSelection;
    bool m_hasConfirmedSelection = false;

    QVector<Annotation> m_annotations;
    QVector<HistoryState> m_undoStates;
    QVector<HistoryState> m_redoStates;

    AnnotationTool m_tool = AnnotationTool::Pen;
    QColor m_color { QStringLiteral("#f97316") };
    int m_strokeWidth = 4;
    bool m_fillShapes = false;

    bool m_selectingInitial = false;
    bool m_movingSelection = false;
    bool m_resizingSelection = false;
    ResizeHandle m_activeHandle = ResizeHandle::None;
    QRect m_dragStartSelection;
    QPointF m_dragStartImage;
    QPointF m_dragCurrentImage;
    HistoryState m_pendingHistorySnapshot;
    bool m_hasPendingSnapshot = false;

    bool m_drawingAnnotation = false;
    QVector<QPointF> m_freehandPoints;

    int m_draggingAnnotationIndex = -1;
    bool m_annotationMoved = false;
    QPointF m_annotationDragStartImage;
    QPointF m_annotationDragLastImage;
    QRect m_dragStartAnnotationRect;

    TopHintBar* m_topHintBar = nullptr;
    FloatingToolbar* m_toolbar = nullptr;
    ToolOptionsPopover* m_optionsPopover = nullptr;
    ColorPickerPopover* m_colorPicker = nullptr;
    QTextEdit* m_inlineTextEdit = nullptr;
    QPointF m_inlineTextImageOrigin;

    QString m_toastMessage;
    bool m_toastIsError = false;
    QTimer m_toastTimer;

    OverlayAction m_lastAction = OverlayAction::None;
    QString m_lastSavedPath;
    bool m_suppressNotifications = false;
    bool m_closeOnAction = true;
    std::function<QString(const QString& defaultPath, const QString& preferredFormat)> m_saveDialogProvider;
    std::function<void(const QImage&)> m_editHandler;
};
