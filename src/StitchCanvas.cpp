#include "StitchCanvas.h"

#include <cstdlib>
#include <QCursor>
#include <QFontMetrics>
#include <QIcon>
#include <QJsonArray>
#include <QJsonValue>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPixmap>
#include <QPoint>
#include <QSize>

namespace {
constexpr const char *CellFormatKey = "cellFormat";
constexpr const char *CellFormatColorsOrNull = "color-or-null-v1";
constexpr int ToolCursorSize = 32;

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
    }
}

void StitchCanvas::setColorSymbols(const QHash<QString, QString> &colorSymbols)
{
    m_colorSymbols = colorSymbols;
    update();
}

void StitchCanvas::clearPattern()
{
    m_cells.fill(QColor());
    update();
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

    updateCanvasSize();
    updateGeometry();
    update();
    emit cellsChanged();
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

QJsonObject StitchCanvas::toJson() const
{
    QJsonObject object;
    object["app"] = "CrossStitchEditor";
    object["version"] = "0.10.00-dev";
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

bool StitchCanvas::cellFromPosition(const QPointF &position, int &gridX, int &gridY) const
{
    if (position.x() < 0 || position.y() < 0) {
        return false;
    }

    gridX = static_cast<int>(position.x()) / m_cellSize;
    gridY = static_cast<int>(position.y()) / m_cellSize;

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

bool StitchCanvas::applyToolAtCell(int gridX, int gridY, Qt::MouseButton button)
{
    const int index = cellIndex(gridX, gridY);

    if (button == Qt::RightButton || (button == Qt::LeftButton && m_currentTool == Tool::Eraser)) {
        if (isEmptyCell(m_cells[index])) {
            return false;
        }

        m_cells[index] = QColor();
        return true;
    }

    if (button == Qt::LeftButton && m_currentTool == Tool::Pencil) {
        if (m_cells[index] == m_currentColor) {
            return false;
        }

        m_cells[index] = m_currentColor;
        return true;
    }

    if (button == Qt::LeftButton && m_currentTool == Tool::Fill) {
        const QColor targetColor = m_cells[index];
        if (targetColor == m_currentColor) {
            return false;
        }

        floodFill(gridX, gridY, targetColor, m_currentColor);
        return true;
    }

    return false;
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
    setFixedSize(m_gridWidth * m_cellSize + 1, m_gridHeight * m_cellSize + 1);
}

QString StitchCanvas::symbolForColor(const QColor &color) const
{
    if (isEmptyCell(color)) {
        return QString();
    }

    return m_colorSymbols.value(color.name(QColor::HexRgb).toLower());
}

QColor StitchCanvas::symbolTextColor(const QColor &fillColor) const
{
    const int brightness = (fillColor.red() * 299 + fillColor.green() * 587 + fillColor.blue() * 114) / 1000;
    return brightness > 130 ? QColor("#111827") : QColor(Qt::white);
}

void StitchCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.fillRect(rect(), QColor("#d0d0d0"));
    const QColor emptyCellColor("#f8fafc");

    for (int y = 0; y < m_gridHeight; ++y) {
        for (int x = 0; x < m_gridWidth; ++x) {
            QRect cellRect(x * m_cellSize, y * m_cellSize, m_cellSize, m_cellSize);
            const QColor cellColor = m_cells[cellIndex(x, y)];

            painter.fillRect(cellRect, isEmptyCell(cellColor) ? emptyCellColor : cellColor);
            painter.setPen(QColor("#b0b0b0"));
            painter.drawRect(cellRect);
        }
    }

    painter.setPen(QPen(Qt::red, 2));

    int centerX = (m_gridWidth * m_cellSize) / 2;
    int centerY = (m_gridHeight * m_cellSize) / 2;

    painter.drawLine(centerX, 0, centerX, m_gridHeight * m_cellSize);
    painter.drawLine(0, centerY, m_gridWidth * m_cellSize, centerY);

    QFont symbolFont = painter.font();
    symbolFont.setBold(true);
    symbolFont.setPixelSize(qMax(12, m_cellSize * 3 / 4));
    painter.setFont(symbolFont);
    const QFontMetrics symbolMetrics(symbolFont);

    for (int y = 0; y < m_gridHeight; ++y) {
        for (int x = 0; x < m_gridWidth; ++x) {
            QRect cellRect(x * m_cellSize, y * m_cellSize, m_cellSize, m_cellSize);
            const QColor cellColor = m_cells[cellIndex(x, y)];
            const QString symbol = symbolForColor(cellColor);

            if (!symbol.isEmpty()) {
                painter.setPen(symbolTextColor(cellColor));
                const QRect textBounds = symbolMetrics.boundingRect(symbol);
                const int textX = cellRect.center().x() - textBounds.width() / 2 - textBounds.left();
                const int textY = cellRect.center().y() - textBounds.height() / 2 - textBounds.top();
                painter.drawText(textX, textY, symbol);
            }
        }
    }
}

void StitchCanvas::mousePressEvent(QMouseEvent *event)
{
    resetDragState();

    int gridX = 0;
    int gridY = 0;
    if (!cellFromPosition(event->position(), gridX, gridY)) {
        return;
    }

    const Qt::MouseButton button = event->button();
    if (button != Qt::LeftButton && button != Qt::RightButton) {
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
    Qt::MouseButton button = Qt::NoButton;
    if (event->buttons() & Qt::RightButton) {
        button = Qt::RightButton;
    } else if (event->buttons() & Qt::LeftButton) {
        button = Qt::LeftButton;
    }

    if (!isContinuousToolButton(button)) {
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
    Q_UNUSED(event);
    resetDragState();
}
