#include "StitchCanvas.h"

#include <QJsonArray>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>

StitchCanvas::StitchCanvas(QWidget *parent)
    : QWidget(parent)
{
    m_cells.resize(m_gridWidth * m_gridHeight);
    m_cells.fill(Qt::white);
    updateCanvasSize();
    setMouseTracking(true);
}

void StitchCanvas::setCurrentColor(const QColor &color)
{
    m_currentColor = color;
}

void StitchCanvas::clearPattern()
{
    m_cells.fill(Qt::white);
    update();
}

void StitchCanvas::resizePattern(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return;
    }

    m_gridWidth = width;
    m_gridHeight = height;
    m_cells.resize(m_gridWidth * m_gridHeight);
    m_cells.fill(Qt::white);

    updateCanvasSize();
    updateGeometry();
    update();
}

QJsonObject StitchCanvas::toJson() const
{
    QJsonObject object;
    object["app"] = "CrossStitchEditor";
    object["version"] = "0.5.00";
    object["width"] = m_gridWidth;
    object["height"] = m_gridHeight;

    QJsonArray cells;
    for (const QColor &color : m_cells) {
        cells.append(color.name(QColor::HexRgb));
    }

    object["cells"] = cells;
    return object;
}

bool StitchCanvas::fromJson(const QJsonObject &object)
{
    const int width = object["width"].toInt();
    const int height = object["height"].toInt();
    const QJsonArray cells = object["cells"].toArray();

    if (width <= 0 || height <= 0) {
        return false;
    }

    if (cells.size() != width * height) {
        return false;
    }

    resizePattern(width, height);

    for (int i = 0; i < cells.size(); ++i) {
        QColor color(cells[i].toString("#ffffff"));

        if (!color.isValid()) {
            color = Qt::white;
        }

        m_cells[i] = color;
    }

    update();

    return true;
}

int StitchCanvas::cellIndex(int x, int y) const
{
    return y * m_gridWidth + x;
}

void StitchCanvas::updateCanvasSize()
{
    setFixedSize(m_gridWidth * m_cellSize + 1, m_gridHeight * m_cellSize + 1);
}

void StitchCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), QColor("#d0d0d0"));

    for (int y = 0; y < m_gridHeight; ++y) {
        for (int x = 0; x < m_gridWidth; ++x) {
            QRect cellRect(x * m_cellSize, y * m_cellSize, m_cellSize, m_cellSize);

            painter.fillRect(cellRect, m_cells[cellIndex(x, y)]);
            painter.setPen(QColor("#b0b0b0"));
            painter.drawRect(cellRect);
        }
    }

    painter.setPen(QPen(Qt::red, 2));

    int centerX = (m_gridWidth * m_cellSize) / 2;
    int centerY = (m_gridHeight * m_cellSize) / 2;

    painter.drawLine(centerX, 0, centerX, m_gridHeight * m_cellSize);
    painter.drawLine(0, centerY, m_gridWidth * m_cellSize, centerY);
}

void StitchCanvas::mousePressEvent(QMouseEvent *event)
{
    int gridX = event->position().x() / m_cellSize;
    int gridY = event->position().y() / m_cellSize;

    if (gridX < 0 || gridX >= m_gridWidth || gridY < 0 || gridY >= m_gridHeight) {
        return;
    }

    if (event->button() == Qt::LeftButton) {
        m_cells[cellIndex(gridX, gridY)] = m_currentColor;
    } else if (event->button() == Qt::RightButton) {
        m_cells[cellIndex(gridX, gridY)] = Qt::white;
    }

    update();
}
