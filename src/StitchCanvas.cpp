#include "StitchCanvas.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>

StitchCanvas::StitchCanvas(QWidget *parent)
    : QWidget(parent)
{
    m_cells.resize(m_gridWidth * m_gridHeight);
    m_cells.fill(Qt::white);

    setMinimumSize(m_gridWidth * m_cellSize + 1, m_gridHeight * m_cellSize + 1);
    setMouseTracking(true);
}

void StitchCanvas::setCurrentColor(const QColor &color)
{
    m_currentColor = color;
}

int StitchCanvas::cellIndex(int x, int y) const
{
    return y * m_gridWidth + x;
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
