#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

class StitchCanvas : public QWidget
{
    Q_OBJECT

public:
    enum class Tool {
        Pencil,
        Eraser,
        Fill
    };

    explicit StitchCanvas(QWidget *parent = nullptr);

    void setCurrentColor(const QColor &color);
    void setCurrentTool(Tool tool);
    void updateToolCursor();
    void setColorSymbols(const QHash<QString, QString> &colorSymbols);
    void clearPattern();
    void resizePattern(int width, int height);
    int stitchCountForColor(const QColor &color) const;
    QHash<QString, int> stitchCountsByColorHex() const;
    void clearColor(const QColor &color);

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &object);

signals:
    void cellsChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int m_gridWidth = 32;
    int m_gridHeight = 32;
    int m_cellSize = 20;
    int m_lastAppliedGridX = -1;
    int m_lastAppliedGridY = -1;
    Qt::MouseButton m_lastAppliedButton = Qt::NoButton;

    QColor m_currentColor = QColor("#2696B6");
    Tool m_currentTool = Tool::Pencil;
    QHash<QString, QString> m_colorSymbols;
    QVector<QColor> m_cells;

    int cellIndex(int x, int y) const;
    bool cellFromPosition(const QPointF &position, int &gridX, int &gridY) const;
    bool isContinuousToolButton(Qt::MouseButton button) const;
    void rememberAppliedCell(int gridX, int gridY, Qt::MouseButton button);
    void resetDragState();
    bool applyToolAtCell(int gridX, int gridY, Qt::MouseButton button);
    bool applyToolAlongLine(int startX, int startY, int endX, int endY, Qt::MouseButton button);
    void floodFill(int x, int y, const QColor &targetColor, const QColor &replacementColor);
    QString symbolForColor(const QColor &color) const;
    QColor symbolTextColor(const QColor &fillColor) const;
    void updateCanvasSize();
};
