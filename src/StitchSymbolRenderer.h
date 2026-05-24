#pragma once

#include <QColor>
#include <QPixmap>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector>

class QPainter;

namespace StitchSymbols {

const QVector<QString> &symbolPool();
QString symbolForIndex(int symbolIndex);
QString normalizedSymbol(const QString &symbol, int fallbackIndex);
QColor symbolInkColor(const QColor &fillColor);
void drawStitchSymbol(
    QPainter &painter,
    const QString &symbol,
    const QRectF &rect,
    const QColor &inkColor = QColor(Qt::black)
);
QPixmap symbolPixmap(
    const QString &symbol,
    const QSize &size,
    const QColor &backgroundColor,
    const QColor &inkColor,
    const QColor &borderColor = QColor()
);

}
