#include "StitchCanvas.h"
#include "StitchSymbolRenderer.h"

#include <cstdlib>
#include <QCursor>
#include <QFontMetrics>
#include <QIcon>
#include <QJsonArray>
#include <QJsonValue>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QSize>

namespace {
constexpr const char *CellFormatKey = "cellFormat";
constexpr const char *CellFormatColorsOrNull = "color-or-null-v1";
constexpr int ToolCursorSize = 32;
constexpr int MinZoomPercent = 25;
constexpr int MaxZoomPercent = 400;
constexpr int DefaultZoomPercent = 100;
constexpr int ZoomStepPercent = 25;

QCursor toolCursorFromIcon(const char *iconPath, int hotX, int hotY, Qt::CursorShape fallbackShape)
{
    const QPixmap pixmap = QIcon(iconPath).pixmap(QSize(ToolCursorSize, ToolCursorSize));
    if (pixmap.isNull()) {
        return QCursor(fallbackShape);
    }

    return QCursor(pixmap, hotX, hotY);
}

bool isEmptyCell(const QColor &color)
{
    return !color.isValid();
}
}

StitchCanvas::StitchCanvas(QWidget *parent)
    : QWidget(parent)
{
    m_cells.resize(m_gridWidth * m_gridHeight);
    m_cells.fill(QColor());
    updateCanvasSize();
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    updateToolCursor();
}

void StitchCanvas::setCurrentColor(const QColor &color)
{
    m_currentColor = color;
}

void StitchCanvas::setCurrentTool(Tool tool)
{
    m_currentTool = tool;
    resetDragState();
    m_isDraggingFloatingPaste = false;
    m_isSelecting = false;
    m_mouseEditSnapshotTaken = false;
    updateToolCursor();
}

void StitchCanvas::updateToolCursor()
{
    switch (m_currentTool) {
    case Tool::Pencil:
        setCursor(toolCursorFromIcon(":/resources/icons/pencil.svg", 4, 28, Qt::CrossCursor));
        break;
    case Tool::Eraser:
        setCursor(toolCursorFromIcon(":/resources/icons/eraser.svg", 13, 27, Qt::CrossCursor));
        break;
    case Tool::Fill:
        setCursor(toolCursorFromIcon(":/resources/icons/fill.svg", 25, 23, Qt::CrossCursor));
        break;
    case Tool::Select:
        setCursor(toolCursorFromIcon(":/resources/icons/select.svg", 6, 6, Qt::CrossCursor));
        break;
    case Tool::Move:
        setCursor(Qt::ArrowCursor);
        break;
    }
}

void StitchCanvas::setColorSymbols(const QHash<QString, QString> &colorSymbols)
{
    m_colorSymbols = colorSymbols;
    update();
}

void StitchCanvas::clearPattern()
{
    clearFloatingPasteState();
    m_cells.fill(QColor());
    clearSelection();
    update();
    emit selectionChanged();
    emit cellsChanged();
}

void StitchCanvas::resizePattern(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return;
    }

    m_gridWidth = width;
    m_gridHeight = height;
    m_cells.resize(m_gridWidth * m_gridHeight);
    m_cells.fill(QColor());
    m_hasSelection = false;
    m_isSelecting = false;
    m_selectionAnchor = QPoint(-1, -1);
    m_selectionCurrent = QPoint(-1, -1);
    m_lastClickedCell = QPoint(-1, -1);
    clearFloatingPasteState();

    updateCanvasSize();
    updateGeometry();
    update();
    emit selectionChanged();
    emit cellsChanged();
}

bool StitchCanvas::setPatternFromCells(int width, int height, const QVector<QColor> &cells)
{
    if (width <= 0 || height <= 0 || cells.size() != width * height) {
        return false;
    }

    m_gridWidth = width;
    m_gridHeight = height;
    m_cells = cells;
    m_hasSelection = false;
    m_isSelecting = false;
    m_selectionAnchor = QPoint(-1, -1);
    m_selectionCurrent = QPoint(-1, -1);
    m_lastClickedCell = QPoint(-1, -1);
    m_mouseEditSnapshotTaken = false;
    clearFloatingPasteState();
    resetDragState();

    updateCanvasSize();
    updateGeometry();
    update();
    emit selectionChanged();
    emit cellsChanged();
    return true;
}

int StitchCanvas::stitchCountForColor(const QColor &color) const
{
    if (!color.isValid()) {
        return 0;
    }

    const QString targetHex = color.name(QColor::HexRgb).toLower();
    int count = 0;

    for (const QColor &cellColor : m_cells) {
        if (!isEmptyCell(cellColor) && cellColor.name(QColor::HexRgb).toLower() == targetHex) {
            ++count;
        }
    }

    return count;
}

QHash<QString, int> StitchCanvas::stitchCountsByColorHex() const
{
    QHash<QString, int> counts;

    for (const QColor &cellColor : m_cells) {
        if (isEmptyCell(cellColor)) {
            continue;
        }

        const QString hex = cellColor.name(QColor::HexRgb).toLower();
        counts[hex] += 1;
    }

    return counts;
}

void StitchCanvas::clearColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }

    const QString targetHex = color.name(QColor::HexRgb).toLower();
    bool changed = false;

    for (QColor &cellColor : m_cells) {
        if (!isEmptyCell(cellColor) && cellColor.name(QColor::HexRgb).toLower() == targetHex) {
            cellColor = QColor();
            changed = true;
        }
    }

    if (changed) {
        update();
        emit cellsChanged();
    }
}

bool StitchCanvas::hasSelection() const
{
    return m_hasSelection;
}

QRect StitchCanvas::selectionRect() const
{
    if (!m_hasSelection) {
        return QRect();
    }

    const int left = qMin(m_selectionAnchor.x(), m_selectionCurrent.x());
    const int top = qMin(m_selectionAnchor.y(), m_selectionCurrent.y());
    const int right = qMax(m_selectionAnchor.x(), m_selectionCurrent.x());
    const int bottom = qMax(m_selectionAnchor.y(), m_selectionCurrent.y());

    return QRect(left, top, right - left + 1, bottom - top + 1).intersected(validGridRect());
}

QSize StitchCanvas::selectionSize() const
{
    return selectionRect().size();
}

StitchCanvas::CellBlock StitchCanvas::selectedCellBlock() const
{
    if (!m_hasSelection) {
        return CellBlock();
    }

    return cellBlockForRect(selectionRect());
}

bool StitchCanvas::clearSelectedCells()
{
    if (!m_hasSelection) {
        return false;
    }

    return clearCellsInRect(selectionRect());
}

void StitchCanvas::selectAll()
{
    if (m_gridWidth <= 0 || m_gridHeight <= 0) {
        return;
    }

    m_hasSelection = true;
    m_isSelecting = false;
    m_selectionAnchor = QPoint(0, 0);
    m_selectionCurrent = QPoint(m_gridWidth - 1, m_gridHeight - 1);
    update();
    emit selectionChanged();
}

void StitchCanvas::clearSelection()
{
    if (!m_hasSelection && !m_isSelecting) {
        return;
    }

    m_hasSelection = false;
    m_isSelecting = false;
    m_selectionAnchor = QPoint(-1, -1);
    m_selectionCurrent = QPoint(-1, -1);
    update();
    emit selectionChanged();
}

bool StitchCanvas::pasteCellBlock(const CellBlock &block, const QPoint &topLeft)
{
    return applyCellBlock(block, topLeft);
}

bool StitchCanvas::hasFloatingPaste() const
{
    return m_hasFloatingPaste;
}

bool StitchCanvas::floatingPasteIsSelectionMove() const
{
    return m_hasFloatingPaste && m_floatingPasteMode == FloatingPasteMode::MoveSelection;
}

void StitchCanvas::startFloatingPaste(const CellBlock &block, const QPoint &topLeft)
{
    if (!block.isValid()) {
        return;
    }

    m_floatingPasteBlock = block;
    m_floatingPasteTopLeft = clampedFloatingPasteTopLeft(topLeft);
    m_floatingPasteDragOffset = QPoint(0, 0);
    m_hasFloatingPaste = true;
    m_isDraggingFloatingPaste = false;
    m_floatingPasteMode = FloatingPasteMode::Paste;
    m_floatingPasteSourceRect = QRect();
    m_hasSelection = false;
    m_isSelecting = false;
    m_selectionAnchor = QPoint(-1, -1);
    m_selectionCurrent = QPoint(-1, -1);
    resetDragState();
    setFocus(Qt::ShortcutFocusReason);
    update();
    emit selectionChanged();
}

bool StitchCanvas::commitFloatingPaste()
{
    if (!m_hasFloatingPaste || !m_floatingPasteBlock.isValid()) {
        return false;
    }

    const CellBlock block = m_floatingPasteBlock;
    const QPoint topLeft = m_floatingPasteTopLeft;
    const QRect clearRect = m_floatingPasteMode == FloatingPasteMode::MoveSelection
        ? m_floatingPasteSourceRect
        : QRect();
    clearFloatingPasteState();
    const bool changed = applyCellBlock(block, topLeft, clearRect);
    update();
    return changed;
}

void StitchCanvas::cancelFloatingPaste()
{
    if (!m_hasFloatingPaste) {
        return;
    }

    const bool restoreSelection = m_floatingPasteMode == FloatingPasteMode::MoveSelection
        && m_floatingPasteSourceRect.isValid()
        && !m_floatingPasteSourceRect.isEmpty();
    const QRect sourceRect = m_floatingPasteSourceRect;

    clearFloatingPasteState();

    if (restoreSelection) {
        const QRect clippedSource = sourceRect.intersected(validGridRect());
        if (clippedSource.isValid() && !clippedSource.isEmpty()) {
            m_hasSelection = true;
            m_selectionAnchor = clippedSource.topLeft();
            m_selectionCurrent = QPoint(clippedSource.right(), clippedSource.bottom());
        }
    }

    update();
    emit selectionChanged();
}

void StitchCanvas::moveFloatingPaste(int deltaX, int deltaY)
{
    if (!m_hasFloatingPaste || (deltaX == 0 && deltaY == 0)) {
        return;
    }

    const QPoint moved = clampedFloatingPasteTopLeft(m_floatingPasteTopLeft + QPoint(deltaX, deltaY));
    if (moved == m_floatingPasteTopLeft) {
        return;
    }

    m_floatingPasteTopLeft = moved;
    update();
}

bool StitchCanvas::hasLastClickedCell() const
{
    return validGridRect().contains(m_lastClickedCell);
}

QPoint StitchCanvas::lastClickedCell() const
{
    return m_lastClickedCell;
}

int StitchCanvas::zoomPercent() const
{
    return m_zoomPercent;
}

void StitchCanvas::setZoomPercent(int percent)
{
    const int clampedPercent = qBound(MinZoomPercent, percent, MaxZoomPercent);
    if (m_zoomPercent == clampedPercent) {
        return;
    }

    m_zoomPercent = clampedPercent;
    updateCanvasSize();
    updateGeometry();
    update();
    emit zoomChanged(m_zoomPercent);
}

void StitchCanvas::zoomIn()
{
    setZoomPercent(m_zoomPercent + ZoomStepPercent);
}

void StitchCanvas::zoomOut()
{
    setZoomPercent(m_zoomPercent - ZoomStepPercent);
}

void StitchCanvas::resetZoom()
{
    setZoomPercent(DefaultZoomPercent);
}

StitchCanvas::PatternSnapshot StitchCanvas::patternSnapshot() const
{
    PatternSnapshot snapshot;
    snapshot.width = m_gridWidth;
    snapshot.height = m_gridHeight;
    snapshot.cells = m_cells;
    snapshot.hasSelection = m_hasSelection;
    snapshot.selectionAnchor = m_selectionAnchor;
    snapshot.selectionCurrent = m_selectionCurrent;
    snapshot.lastClickedCell = m_lastClickedCell;
    return snapshot;
}

void StitchCanvas::restorePatternSnapshot(const PatternSnapshot &snapshot)
{
    if (!snapshot.isValid()) {
        return;
    }

    m_gridWidth = snapshot.width;
    m_gridHeight = snapshot.height;
    m_cells = snapshot.cells;
    m_hasSelection = snapshot.hasSelection;
    m_isSelecting = false;
    m_selectionAnchor = snapshot.selectionAnchor;
    m_selectionCurrent = snapshot.selectionCurrent;
    m_lastClickedCell = snapshot.lastClickedCell;
    m_mouseEditSnapshotTaken = false;
    clearFloatingPasteState();

    updateCanvasSize();
    updateGeometry();
    update();
    emit selectionChanged();
    emit cellsChanged();
}

QJsonObject StitchCanvas::toJson() const
{
    QJsonObject object;
    object["app"] = "CrossStitchEditor";
    object["version"] = "0.25";
    object[CellFormatKey] = CellFormatColorsOrNull;
    object["width"] = m_gridWidth;
    object["height"] = m_gridHeight;

    QJsonArray cells;
    for (const QColor &color : m_cells) {
        if (isEmptyCell(color)) {
            cells.append(QJsonValue(QJsonValue::Null));
        } else {
            cells.append(color.name(QColor::HexRgb));
        }
    }

    object["cells"] = cells;
    return object;
}

bool StitchCanvas::fromJson(const QJsonObject &object)
{
    const int width = object["width"].toInt();
    const int height = object["height"].toInt();
    const QJsonArray cells = object["cells"].toArray();
    const bool usesExplicitEmptyCells = object[CellFormatKey].toString() == CellFormatColorsOrNull;

    if (width <= 0 || height <= 0) {
        return false;
    }

    if (cells.size() != width * height) {
        return false;
    }

    resizePattern(width, height);

    for (int i = 0; i < cells.size(); ++i) {
        const QJsonValue cell = cells[i];
        QColor color;

        if (cell.isNull() || (cell.isString() && cell.toString().isEmpty())) {
            m_cells[i] = QColor();
            continue;
        }

        color = QColor(cell.toString());

        if (!color.isValid()) {
            m_cells[i] = QColor();
            continue;
        }

        if (!usesExplicitEmptyCells && color.name(QColor::HexRgb).compare("#ffffff", Qt::CaseInsensitive) == 0) {
            m_cells[i] = QColor();
            continue;
        }

        m_cells[i] = color;
    }

    update();
    emit cellsChanged();

    return true;
}

int StitchCanvas::cellIndex(int x, int y) const
{
    return y * m_gridWidth + x;
}

int StitchCanvas::effectiveCellSize() const
{
    return qMax(1, (m_baseCellSize * m_zoomPercent + 50) / 100);
}

int StitchCanvas::chartLeftMargin() const
{
    return qMax(30, effectiveCellSize() * 2);
}

int StitchCanvas::chartTopMargin() const
{
    return qMax(24, effectiveCellSize() * 2);
}

QPoint StitchCanvas::chartOrigin() const
{
    return QPoint(chartLeftMargin(), chartTopMargin());
}

bool StitchCanvas::cellFromPosition(const QPointF &position, int &gridX, int &gridY) const
{
    const QPoint origin = chartOrigin();
    if (position.x() < origin.x() || position.y() < origin.y()) {
        return false;
    }

    const int cellSize = effectiveCellSize();
    gridX = static_cast<int>(position.x() - origin.x()) / cellSize;
    gridY = static_cast<int>(position.y() - origin.y()) / cellSize;

    return gridX >= 0 && gridX < m_gridWidth && gridY >= 0 && gridY < m_gridHeight;
}

bool StitchCanvas::isContinuousToolButton(Qt::MouseButton button) const
{
    return button == Qt::RightButton
        || (button == Qt::LeftButton && (m_currentTool == Tool::Pencil || m_currentTool == Tool::Eraser));
}

void StitchCanvas::rememberAppliedCell(int gridX, int gridY, Qt::MouseButton button)
{
    m_lastAppliedGridX = gridX;
    m_lastAppliedGridY = gridY;
    m_lastAppliedButton = button;
}

void StitchCanvas::resetDragState()
{
    m_lastAppliedGridX = -1;
    m_lastAppliedGridY = -1;
    m_lastAppliedButton = Qt::NoButton;
}

void StitchCanvas::beginMouseEditIfNeeded()
{
    if (m_mouseEditSnapshotTaken) {
        return;
    }

    emit editAboutToChange();
    m_mouseEditSnapshotTaken = true;
}

bool StitchCanvas::applyToolAtCell(int gridX, int gridY, Qt::MouseButton button)
{
    const int index = cellIndex(gridX, gridY);

    if (button == Qt::RightButton || (button == Qt::LeftButton && m_currentTool == Tool::Eraser)) {
        if (isEmptyCell(m_cells[index])) {
            return false;
        }

        beginMouseEditIfNeeded();
        m_cells[index] = QColor();
        return true;
    }

    if (button == Qt::LeftButton && m_currentTool == Tool::Pencil) {
        if (m_cells[index] == m_currentColor) {
            return false;
        }

        beginMouseEditIfNeeded();
        m_cells[index] = m_currentColor;
        return true;
    }

    if (button == Qt::LeftButton && m_currentTool == Tool::Fill) {
        const QColor targetColor = m_cells[index];
        if (targetColor == m_currentColor) {
            return false;
        }

        beginMouseEditIfNeeded();
        floodFill(gridX, gridY, targetColor, m_currentColor);
        return true;
    }

    return false;
}

QRect StitchCanvas::validGridRect() const
{
    return QRect(0, 0, m_gridWidth, m_gridHeight);
}

bool StitchCanvas::applyCellBlock(const CellBlock &block, const QPoint &topLeft, const QRect &clearRect)
{
    if (!block.isValid()) {
        return false;
    }

    bool changed = false;

    const QRect clippedClearRect = clearRect.intersected(validGridRect());
    if (clippedClearRect.isValid() && !clippedClearRect.isEmpty()) {
        for (int y = clippedClearRect.top(); y <= clippedClearRect.bottom(); ++y) {
            for (int x = clippedClearRect.left(); x <= clippedClearRect.right(); ++x) {
                QColor &cellColor = m_cells[cellIndex(x, y)];
                if (isEmptyCell(cellColor)) {
                    continue;
                }

                cellColor = QColor();
                changed = true;
            }
        }
    }

    const QRect pasteRect(topLeft, QSize(block.width, block.height));
    const QRect clippedPasteRect = pasteRect.intersected(validGridRect());

    for (int y = 0; y < block.height; ++y) {
        const int targetY = topLeft.y() + y;
        if (targetY < 0 || targetY >= m_gridHeight) {
            continue;
        }

        for (int x = 0; x < block.width; ++x) {
            const int targetX = topLeft.x() + x;
            if (targetX < 0 || targetX >= m_gridWidth) {
                continue;
            }

            const QColor newColor = block.cells[y * block.width + x];
            QColor &cellColor = m_cells[cellIndex(targetX, targetY)];
            if (cellColor == newColor) {
                continue;
            }

            cellColor = newColor;
            changed = true;
        }
    }

    if (clippedPasteRect.isValid() && !clippedPasteRect.isEmpty()) {
        m_hasSelection = true;
        m_selectionAnchor = clippedPasteRect.topLeft();
        m_selectionCurrent = QPoint(clippedPasteRect.right(), clippedPasteRect.bottom());
    }

    update();
    emit selectionChanged();

    if (changed) {
        emit cellsChanged();
    }

    return changed;
}

QPoint StitchCanvas::clampedFloatingPasteTopLeft(const QPoint &topLeft) const
{
    if (!m_floatingPasteBlock.isValid() || m_gridWidth <= 0 || m_gridHeight <= 0) {
        return QPoint(0, 0);
    }

    const int minX = m_floatingPasteBlock.width <= m_gridWidth ? 0 : m_gridWidth - m_floatingPasteBlock.width;
    const int maxX = m_floatingPasteBlock.width <= m_gridWidth ? m_gridWidth - m_floatingPasteBlock.width : 0;
    const int minY = m_floatingPasteBlock.height <= m_gridHeight ? 0 : m_gridHeight - m_floatingPasteBlock.height;
    const int maxY = m_floatingPasteBlock.height <= m_gridHeight ? m_gridHeight - m_floatingPasteBlock.height : 0;

    return QPoint(qBound(minX, topLeft.x(), maxX), qBound(minY, topLeft.y(), maxY));
}

QRect StitchCanvas::floatingPasteRect() const
{
    if (!m_hasFloatingPaste || !m_floatingPasteBlock.isValid()) {
        return QRect();
    }

    return QRect(m_floatingPasteTopLeft, QSize(m_floatingPasteBlock.width, m_floatingPasteBlock.height));
}

bool StitchCanvas::floatingPasteContainsCell(const QPoint &cell) const
{
    return floatingPasteRect().contains(cell);
}

void StitchCanvas::clearFloatingPasteState()
{
    m_hasFloatingPaste = false;
    m_isDraggingFloatingPaste = false;
    m_floatingPasteTopLeft = QPoint(0, 0);
    m_floatingPasteDragOffset = QPoint(0, 0);
    m_floatingPasteBlock = CellBlock();
    m_floatingPasteMode = FloatingPasteMode::Paste;
    m_floatingPasteSourceRect = QRect();
}

StitchCanvas::CellBlock StitchCanvas::cellBlockForRect(const QRect &gridRect) const
{
    const QRect clippedRect = gridRect.intersected(validGridRect());
    if (!clippedRect.isValid() || clippedRect.isEmpty()) {
        return CellBlock();
    }

    CellBlock block;
    block.width = clippedRect.width();
    block.height = clippedRect.height();
    block.cells.reserve(block.width * block.height);

    for (int y = clippedRect.top(); y <= clippedRect.bottom(); ++y) {
        for (int x = clippedRect.left(); x <= clippedRect.right(); ++x) {
            block.cells.append(m_cells[cellIndex(x, y)]);
        }
    }

    return block;
}

bool StitchCanvas::clearCellsInRect(const QRect &gridRect)
{
    const QRect clippedRect = gridRect.intersected(validGridRect());
    if (!clippedRect.isValid() || clippedRect.isEmpty()) {
        return false;
    }

    bool changed = false;
    for (int y = clippedRect.top(); y <= clippedRect.bottom(); ++y) {
        for (int x = clippedRect.left(); x <= clippedRect.right(); ++x) {
            QColor &cellColor = m_cells[cellIndex(x, y)];
            if (isEmptyCell(cellColor)) {
                continue;
            }

            cellColor = QColor();
            changed = true;
        }
    }

    if (changed) {
        update();
        emit cellsChanged();
    }

    return changed;
}

bool StitchCanvas::applyToolAlongLine(int startX, int startY, int endX, int endY, Qt::MouseButton button)
{
    bool changed = false;
    int currentX = startX;
    int currentY = startY;
    const int deltaX = std::abs(endX - startX);
    const int deltaY = -std::abs(endY - startY);
    const int stepX = startX < endX ? 1 : -1;
    const int stepY = startY < endY ? 1 : -1;
    int error = deltaX + deltaY;

    while (currentX != endX || currentY != endY) {
        const int doubledError = 2 * error;
        if (doubledError >= deltaY) {
            error += deltaY;
            currentX += stepX;
        }
        if (doubledError <= deltaX) {
            error += deltaX;
            currentY += stepY;
        }

        changed = applyToolAtCell(currentX, currentY, button) || changed;
    }

    return changed;
}

void StitchCanvas::floodFill(int x, int y, const QColor &targetColor, const QColor &replacementColor)
{
    if (targetColor == replacementColor) {
        return;
    }

    QVector<QPoint> cellsToCheck;
    cellsToCheck.append(QPoint(x, y));

    while (!cellsToCheck.isEmpty()) {
        const QPoint cell = cellsToCheck.takeLast();

        if (cell.x() < 0 || cell.x() >= m_gridWidth || cell.y() < 0 || cell.y() >= m_gridHeight) {
            continue;
        }

        const int index = cellIndex(cell.x(), cell.y());
        if (m_cells[index] != targetColor) {
            continue;
        }

        m_cells[index] = replacementColor;

        cellsToCheck.append(QPoint(cell.x() + 1, cell.y()));
        cellsToCheck.append(QPoint(cell.x() - 1, cell.y()));
        cellsToCheck.append(QPoint(cell.x(), cell.y() + 1));
        cellsToCheck.append(QPoint(cell.x(), cell.y() - 1));
    }
}

void StitchCanvas::updateCanvasSize()
{
    const int cellSize = effectiveCellSize();
    setFixedSize(
        chartLeftMargin() + m_gridWidth * cellSize + 1,
        chartTopMargin() + m_gridHeight * cellSize + 1
    );
}

QString StitchCanvas::symbolForColor(const QColor &color) const
{
    if (isEmptyCell(color)) {
        return QString();
    }

    return m_colorSymbols.value(color.name(QColor::HexRgb).toLower());
}

bool StitchCanvas::startFloatingSelectionMove(const QPoint &grabCell)
{
    if (m_hasFloatingPaste || !m_hasSelection) {
        return false;
    }

    const QRect selectedRect = selectionRect();
    if (!selectedRect.contains(grabCell)) {
        return false;
    }

    const CellBlock block = cellBlockForRect(selectedRect);
    if (!block.isValid()) {
        return false;
    }

    m_floatingPasteBlock = block;
    m_floatingPasteMode = FloatingPasteMode::MoveSelection;
    m_floatingPasteSourceRect = selectedRect;
    m_floatingPasteTopLeft = clampedFloatingPasteTopLeft(selectedRect.topLeft());
    m_floatingPasteDragOffset = grabCell - m_floatingPasteTopLeft;
    m_hasFloatingPaste = true;
    m_isDraggingFloatingPaste = false;
    m_hasSelection = false;
    m_isSelecting = false;
    m_selectionAnchor = QPoint(-1, -1);
    m_selectionCurrent = QPoint(-1, -1);
    resetDragState();
    setFocus(Qt::ShortcutFocusReason);
    emit floatingSelectionMoveStarted();
    update();
    emit selectionChanged();
    return true;
}

void StitchCanvas::drawStitchSymbolInCell(QPainter &painter, const QColor &cellColor, const QRectF &cellRect) const
{
    const QString symbol = symbolForColor(cellColor);
    if (symbol.isEmpty()) {
        return;
    }

    StitchSymbols::drawStitchSymbol(
        painter,
        symbol,
        cellRect.adjusted(1.0, 1.0, -1.0, -1.0),
        StitchSymbols::symbolInkColor(cellColor)
    );
}

void StitchCanvas::drawFloatingSourceClearPreview(
    QPainter &painter,
    const QPoint &origin,
    int cellSize,
    const QColor &emptyCellColor
) const
{
    if (!floatingPasteIsSelectionMove()) {
        return;
    }

    const QRect visibleSourceRect = m_floatingPasteSourceRect.intersected(validGridRect());
    if (!visibleSourceRect.isValid() || visibleSourceRect.isEmpty()) {
        return;
    }

    painter.save();
    const QColor emptyPreviewColor(emptyCellColor.red(), emptyCellColor.green(), emptyCellColor.blue(), 235);
    const QColor sourceGridColor(148, 163, 184, 130);

    for (int gridY = visibleSourceRect.top(); gridY <= visibleSourceRect.bottom(); ++gridY) {
        for (int gridX = visibleSourceRect.left(); gridX <= visibleSourceRect.right(); ++gridX) {
            const QRectF cellRect(
                origin.x() + gridX * cellSize,
                origin.y() + gridY * cellSize,
                cellSize,
                cellSize
            );
            painter.fillRect(cellRect, emptyPreviewColor);
            painter.setPen(QPen(sourceGridColor, qMax<qreal>(1.0, cellSize * 0.025)));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(cellRect.adjusted(0.5, 0.5, -0.5, -0.5));
        }
    }

    painter.restore();
}

void StitchCanvas::drawFloatingPaste(QPainter &painter, const QPoint &origin, int cellSize, const QColor &emptyCellColor) const
{
    if (!m_hasFloatingPaste || !m_floatingPasteBlock.isValid()) {
        return;
    }

    const QRect visiblePasteRect = floatingPasteRect().intersected(validGridRect());
    if (!visiblePasteRect.isValid() || visiblePasteRect.isEmpty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const QColor emptyPreviewColor(emptyCellColor.red(), emptyCellColor.green(), emptyCellColor.blue(), 230);
    const QColor previewGridColor(217, 119, 6, 145);

    for (int gridY = visiblePasteRect.top(); gridY <= visiblePasteRect.bottom(); ++gridY) {
        for (int gridX = visiblePasteRect.left(); gridX <= visiblePasteRect.right(); ++gridX) {
            const int blockX = gridX - m_floatingPasteTopLeft.x();
            const int blockY = gridY - m_floatingPasteTopLeft.y();
            const QColor pastedColor = m_floatingPasteBlock.cells[blockY * m_floatingPasteBlock.width + blockX];
            const QRectF cellRect(
                origin.x() + gridX * cellSize,
                origin.y() + gridY * cellSize,
                cellSize,
                cellSize
            );

            if (isEmptyCell(pastedColor)) {
                painter.fillRect(cellRect, emptyPreviewColor);
            } else {
                painter.fillRect(cellRect, pastedColor);
                drawStitchSymbolInCell(painter, pastedColor, cellRect);
            }

            painter.setPen(QPen(previewGridColor, qMax<qreal>(1.0, cellSize * 0.035)));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(cellRect.adjusted(0.5, 0.5, -0.5, -0.5));
        }
    }

    const QRectF outlineRect(
        origin.x() + visiblePasteRect.left() * cellSize,
        origin.y() + visiblePasteRect.top() * cellSize,
        visiblePasteRect.width() * cellSize,
        visiblePasteRect.height() * cellSize
    );
    painter.fillRect(outlineRect.adjusted(1.0, 1.0, -1.0, -1.0), QColor(245, 158, 11, 34));

    QPen outlinePen(QColor("#d97706"), qBound(2, cellSize / 7, 5));
    outlinePen.setStyle(Qt::DashDotLine);
    painter.setPen(outlinePen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(outlineRect.adjusted(1.0, 1.0, -1.0, -1.0));

    const qreal handleSize = qBound<qreal>(4.0, cellSize * 0.28, 10.0);
    const QVector<QPointF> handleCenters = {
        outlineRect.topLeft(),
        outlineRect.topRight(),
        outlineRect.bottomLeft(),
        outlineRect.bottomRight()
    };
    painter.setPen(QPen(QColor("#92400e"), 1.0));
    painter.setBrush(QColor("#fbbf24"));
    for (const QPointF &center : handleCenters) {
        const QRectF handleRect(
            center.x() - handleSize / 2.0,
            center.y() - handleSize / 2.0,
            handleSize,
            handleSize
        );
        painter.drawRect(handleRect);
    }
    painter.restore();
}

void StitchCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.fillRect(rect(), QColor("#d0d0d0"));
    const QColor emptyCellColor("#f8fafc");
    const int cellSize = effectiveCellSize();
    const QPoint origin = chartOrigin();

    for (int y = 0; y < m_gridHeight; ++y) {
        for (int x = 0; x < m_gridWidth; ++x) {
            QRect cellRect(origin.x() + x * cellSize, origin.y() + y * cellSize, cellSize, cellSize);
            const QColor cellColor = m_cells[cellIndex(x, y)];

            painter.fillRect(cellRect, isEmptyCell(cellColor) ? emptyCellColor : cellColor);
            painter.setPen(QColor("#b0b0b0"));
            painter.drawRect(cellRect);
        }
    }

    QPen majorGridPen(QColor("#64748b"), qBound(1, cellSize / 12, 3));
    painter.setPen(majorGridPen);

    for (int x = 10; x < m_gridWidth; x += 10) {
        const int lineX = origin.x() + x * cellSize;
        painter.drawLine(lineX, origin.y(), lineX, origin.y() + m_gridHeight * cellSize);
    }

    for (int y = 10; y < m_gridHeight; y += 10) {
        const int lineY = origin.y() + y * cellSize;
        painter.drawLine(origin.x(), lineY, origin.x() + m_gridWidth * cellSize, lineY);
    }

    painter.setPen(QPen(Qt::red, qBound(1, cellSize / 10, 4)));

    int centerX = origin.x() + (m_gridWidth * cellSize) / 2;
    int centerY = origin.y() + (m_gridHeight * cellSize) / 2;

    painter.drawLine(centerX, origin.y(), centerX, origin.y() + m_gridHeight * cellSize);
    painter.drawLine(origin.x(), centerY, origin.x() + m_gridWidth * cellSize, centerY);

    QFont numberFont = painter.font();
    numberFont.setBold(true);
    numberFont.setPixelSize(qBound(8, cellSize / 2, 18));
    painter.setFont(numberFont);
    painter.setPen(QColor("#374151"));
    const QFontMetrics numberMetrics(numberFont);
    const int numberPadding = qMax(2, cellSize / 6);

    for (int x = 10; x <= m_gridWidth; x += 10) {
        const QString label = QString::number(x);
        const int lineX = origin.x() + x * cellSize;
        const int labelWidth = numberMetrics.horizontalAdvance(label) + numberPadding * 2;
        const QRect numberRect(
            lineX - labelWidth / 2,
            0,
            labelWidth,
            origin.y() - 2
        );
        painter.drawText(numberRect, Qt::AlignHCenter | Qt::AlignBottom, label);
    }

    for (int y = 10; y <= m_gridHeight; y += 10) {
        const QString label = QString::number(y);
        const int lineY = origin.y() + y * cellSize;
        const int labelHeight = numberMetrics.height();
        const QRect numberRect(
            0,
            lineY - labelHeight / 2,
            origin.x() - 4,
            labelHeight
        );
        painter.drawText(numberRect, Qt::AlignRight | Qt::AlignVCenter, label);
    }

    if (cellSize >= 8) {
        for (int y = 0; y < m_gridHeight; ++y) {
            for (int x = 0; x < m_gridWidth; ++x) {
                QRect cellRect(origin.x() + x * cellSize, origin.y() + y * cellSize, cellSize, cellSize);
                const QColor cellColor = m_cells[cellIndex(x, y)];
                drawStitchSymbolInCell(painter, cellColor, QRectF(cellRect));
            }
        }
    }

    drawFloatingSourceClearPreview(painter, origin, cellSize, emptyCellColor);
    drawFloatingPaste(painter, origin, cellSize, emptyCellColor);

    if (m_hasSelection) {
        const QRect selectedCells = selectionRect();
        if (selectedCells.isValid() && !selectedCells.isEmpty()) {
            const QRect selectedPixels(
                origin.x() + selectedCells.left() * cellSize,
                origin.y() + selectedCells.top() * cellSize,
                selectedCells.width() * cellSize,
                selectedCells.height() * cellSize
            );

            painter.fillRect(selectedPixels.adjusted(1, 1, -1, -1), QColor(37, 99, 235, 24));

            QPen selectionPen(QColor("#1d4ed8"), qBound(1, cellSize / 12, 3));
            selectionPen.setStyle(Qt::DashLine);
            painter.setPen(selectionPen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(selectedPixels.adjusted(1, 1, -1, -1));
        }
    }
}

void StitchCanvas::keyPressEvent(QKeyEvent *event)
{
    if (m_hasFloatingPaste) {
        const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        switch (event->key()) {
        case Qt::Key_Left:
            moveFloatingPaste(-step, 0);
            event->accept();
            return;
        case Qt::Key_Right:
            moveFloatingPaste(step, 0);
            event->accept();
            return;
        case Qt::Key_Up:
            moveFloatingPaste(0, -step);
            event->accept();
            return;
        case Qt::Key_Down:
            moveFloatingPaste(0, step);
            event->accept();
            return;
        case Qt::Key_Enter:
        case Qt::Key_Return:
            emit floatingPasteCommitRequested();
            event->accept();
            return;
        case Qt::Key_Escape:
            emit floatingPasteCancelRequested();
            event->accept();
            return;
        default:
            break;
        }
    }

    if (m_currentTool == Tool::Move && m_hasSelection) {
        const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        QPoint delta;
        switch (event->key()) {
        case Qt::Key_Left:
            delta = QPoint(-step, 0);
            break;
        case Qt::Key_Right:
            delta = QPoint(step, 0);
            break;
        case Qt::Key_Up:
            delta = QPoint(0, -step);
            break;
        case Qt::Key_Down:
            delta = QPoint(0, step);
            break;
        default:
            break;
        }

        if (!delta.isNull() && startFloatingSelectionMove(selectionRect().topLeft())) {
            moveFloatingPaste(delta.x(), delta.y());
            event->accept();
            return;
        }
    }

    QWidget::keyPressEvent(event);
}

void StitchCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    resetDragState();
    m_mouseEditSnapshotTaken = false;

    int gridX = 0;
    int gridY = 0;
    if (!cellFromPosition(event->position(), gridX, gridY)) {
        return;
    }
    m_lastClickedCell = QPoint(gridX, gridY);

    const Qt::MouseButton button = event->button();
    if (button != Qt::LeftButton && button != Qt::RightButton) {
        return;
    }

    if (m_hasFloatingPaste) {
        if (m_currentTool == Tool::Move && button == Qt::LeftButton && floatingPasteContainsCell(QPoint(gridX, gridY))) {
            m_isDraggingFloatingPaste = true;
            m_floatingPasteDragOffset = QPoint(gridX, gridY) - m_floatingPasteTopLeft;
        }
        return;
    }

    if (m_currentTool == Tool::Move && button == Qt::LeftButton && m_hasSelection) {
        if (startFloatingSelectionMove(QPoint(gridX, gridY))) {
            m_isDraggingFloatingPaste = true;
        }
        return;
    }

    if (m_currentTool == Tool::Select) {
        if (button != Qt::LeftButton) {
            return;
        }

        m_hasSelection = true;
        m_isSelecting = true;
        m_selectionAnchor = QPoint(gridX, gridY);
        m_selectionCurrent = QPoint(gridX, gridY);
        update();
        emit selectionChanged();
        return;
    }

    const bool changed = applyToolAtCell(gridX, gridY, button);

    if (isContinuousToolButton(button)) {
        rememberAppliedCell(gridX, gridY, button);
    }

    if (changed) {
        update();
        emit cellsChanged();
    }
}

void StitchCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (m_hasFloatingPaste && m_isDraggingFloatingPaste && m_currentTool == Tool::Move) {
        int gridX = 0;
        int gridY = 0;
        if (!cellFromPosition(event->position(), gridX, gridY)) {
            return;
        }

        const QPoint moved = clampedFloatingPasteTopLeft(QPoint(gridX, gridY) - m_floatingPasteDragOffset);
        if (moved != m_floatingPasteTopLeft) {
            m_floatingPasteTopLeft = moved;
            update();
        }
        return;
    }

    Qt::MouseButton button = Qt::NoButton;
    if (event->buttons() & Qt::RightButton) {
        button = Qt::RightButton;
    } else if (event->buttons() & Qt::LeftButton) {
        button = Qt::LeftButton;
    }

    if (!isContinuousToolButton(button)) {
        if (m_currentTool == Tool::Select && (event->buttons() & Qt::LeftButton)) {
            int gridX = 0;
            int gridY = 0;
            if (!m_isSelecting || !cellFromPosition(event->position(), gridX, gridY)) {
                return;
            }

            const QPoint newCurrent(gridX, gridY);
            if (newCurrent == m_selectionCurrent) {
                return;
            }

            m_selectionCurrent = newCurrent;
            update();
            emit selectionChanged();
        }
        return;
    }

    int gridX = 0;
    int gridY = 0;
    if (!cellFromPosition(event->position(), gridX, gridY)) {
        resetDragState();
        return;
    }

    if (gridX == m_lastAppliedGridX && gridY == m_lastAppliedGridY && button == m_lastAppliedButton) {
        return;
    }

    bool changed = false;
    if (m_lastAppliedGridX >= 0 && m_lastAppliedGridY >= 0 && button == m_lastAppliedButton) {
        changed = applyToolAlongLine(m_lastAppliedGridX, m_lastAppliedGridY, gridX, gridY, button);
    } else {
        changed = applyToolAtCell(gridX, gridY, button);
    }

    rememberAppliedCell(gridX, gridY, button);

    if (changed) {
        update();
        emit cellsChanged();
    }
}

void StitchCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_hasFloatingPaste && m_isDraggingFloatingPaste && event->button() == Qt::LeftButton) {
        m_isDraggingFloatingPaste = false;
        return;
    }

    if (m_currentTool == Tool::Select && event->button() == Qt::LeftButton) {
        int gridX = 0;
        int gridY = 0;
        if (cellFromPosition(event->position(), gridX, gridY)) {
            m_selectionCurrent = QPoint(gridX, gridY);
        }
        m_isSelecting = false;
        m_mouseEditSnapshotTaken = false;
        update();
        emit selectionChanged();
        return;
    }

    resetDragState();
    m_mouseEditSnapshotTaken = false;
}
