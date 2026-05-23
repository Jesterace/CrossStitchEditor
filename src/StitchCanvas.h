#pragma once

#include <QColor>
#include <QJsonObject>
#include <QVector>
#include <QWidget>

class StitchCanvas : public QWidget
{
public:
    explicit StitchCanvas(QWidget *parent = nullptr);

    void setCurrentColor(const QColor &color);
    void clearPattern();
    void resizePattern(int width, int height);

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &object);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    int m_gridWidth = 32;
    int m_gridHeight = 32;
    int m_cellSize = 20;

    QColor m_currentColor = QColor("#3b82f6");
    QVector<QColor> m_cells;

    int cellIndex(int x, int y) const;
    void updateCanvasSize();
};
