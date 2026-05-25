#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>
#include <QWidget>

class QKeyEvent;

class StitchCanvas : public QWidget
{
    Q_OBJECT

public:
    enum class Tool {
        Pencil,
        Eraser,
        Fill,
        Select,
        Move
    };

    struct CellBlock {
        int width = 0;
        int height = 0;
        QVector<QColor> cells;

        bool isValid() const
        {
            return width > 0 && height > 0 && cells.size() == width * height;
        }
    };

    struct PatternSnapshot {
        int width = 0;
        int height = 0;
        QVector<QColor> cells;
        bool hasSelection = false;
        QPoint selectionAnchor = QPoint(-1, -1);
        QPoint selectionCurrent = QPoint(-1, -1);
        QPoint lastClickedCell = QPoint(-1, -1);

        bool isValid() const
        {
            return width > 0 && height > 0 && cells.size() == width * height;
        }
    };

    explicit StitchCanvas(QWidget *parent = nullptr);

    void setCurrentColor(const QColor &color);
    void setCurrentTool(Tool tool);
    void updateToolCursor();
    void setColorSymbols(const QHash<QString, QString> &colorSymbols);
    void clearPattern();
    void resizePattern(int width, int height);
    bool setPatternFromCells(int width, int height, const QVector<QColor> &cells);
    int stitchCountForColor(const QColor &color) const;
    QHash<QString, int> stitchCountsByColorHex() const;
    void clearColor(const QColor &color);
    bool hasSelection() const;
    QRect selectionRect() const;
    QSize selectionSize() const;
    CellBlock selectedCellBlock() const;
    bool clearSelectedCells();
    void selectAll();
    void clearSelection();
    bool pasteCellBlock(const CellBlock &block, const QPoint &topLeft);
    bool hasFloatingPaste() const;
    bool floatingPasteIsSelectionMove() const;
    void startFloatingPaste(const CellBlock &block, const QPoint &topLeft);
    bool commitFloatingPaste();
    void cancelFloatingPaste();
    void moveFloatingPaste(int deltaX, int deltaY);
    bool hasLastClickedCell() const;
    QPoint lastClickedCell() const;
    int zoomPercent() const;
    void setZoomPercent(int percent);
    void zoomIn();
    void zoomOut();
    void resetZoom();
    PatternSnapshot patternSnapshot() const;
    void restorePatternSnapshot(const PatternSnapshot &snapshot);

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &object);

signals:
    void editAboutToChange();
    void cellsChanged();
    void selectionChanged();
    void zoomChanged(int percent);
    void floatingPasteCommitRequested();
    void floatingPasteCancelRequested();
    void floatingSelectionMoveStarted();

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    enum class FloatingPasteMode {
        Paste,
        MoveSelection
    };

    int m_gridWidth = 32;
    int m_gridHeight = 32;
    int m_baseCellSize = 20;
    int m_zoomPercent = 100;
    int m_lastAppliedGridX = -1;
    int m_lastAppliedGridY = -1;
    Qt::MouseButton m_lastAppliedButton = Qt::NoButton;
    bool m_hasSelection = false;
    bool m_isSelecting = false;
    QPoint m_selectionAnchor = QPoint(-1, -1);
    QPoint m_selectionCurrent = QPoint(-1, -1);
    QPoint m_lastClickedCell = QPoint(-1, -1);
    bool m_mouseEditSnapshotTaken = false;
    bool m_hasFloatingPaste = false;
    bool m_isDraggingFloatingPaste = false;
    QPoint m_floatingPasteTopLeft = QPoint(0, 0);
    QPoint m_floatingPasteDragOffset = QPoint(0, 0);
    CellBlock m_floatingPasteBlock;
    FloatingPasteMode m_floatingPasteMode = FloatingPasteMode::Paste;
    QRect m_floatingPasteSourceRect;

    QColor m_currentColor = QColor("#2696B6");
    Tool m_currentTool = Tool::Pencil;
    QHash<QString, QString> m_colorSymbols;
    QVector<QColor> m_cells;

    int effectiveCellSize() const;
    int chartLeftMargin() const;
    int chartTopMargin() const;
    QPoint chartOrigin() const;
    int cellIndex(int x, int y) const;
    bool cellFromPosition(const QPointF &position, int &gridX, int &gridY) const;
    bool isContinuousToolButton(Qt::MouseButton button) const;
    void rememberAppliedCell(int gridX, int gridY, Qt::MouseButton button);
    void resetDragState();
    void beginMouseEditIfNeeded();
    bool applyToolAtCell(int gridX, int gridY, Qt::MouseButton button);
    bool applyToolAlongLine(int startX, int startY, int endX, int endY, Qt::MouseButton button);
    void floodFill(int x, int y, const QColor &targetColor, const QColor &replacementColor);
    QRect validGridRect() const;
    bool applyCellBlock(const CellBlock &block, const QPoint &topLeft, const QRect &clearRect = QRect());
    CellBlock cellBlockForRect(const QRect &gridRect) const;
    bool clearCellsInRect(const QRect &gridRect);
    QString symbolForColor(const QColor &color) const;
    bool startFloatingSelectionMove(const QPoint &grabCell);
    QPoint clampedFloatingPasteTopLeft(const QPoint &topLeft) const;
    QRect floatingPasteRect() const;
    bool floatingPasteContainsCell(const QPoint &cell) const;
    void clearFloatingPasteState();
    void drawStitchSymbolInCell(QPainter &painter, const QColor &cellColor, const QRectF &cellRect) const;
    void drawFloatingSourceClearPreview(QPainter &painter, const QPoint &origin, int cellSize, const QColor &emptyCellColor) const;
    void drawFloatingPaste(QPainter &painter, const QPoint &origin, int cellSize, const QColor &emptyCellColor) const;
    void updateCanvasSize();
};
