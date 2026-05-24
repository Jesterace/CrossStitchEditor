#pragma once

#include <QColor>
#include <QString>
#include <QVector>

struct DmcColor {
    QString code;
    QString name;
    QString hex;
};

namespace DmcColorDatabase {
const QVector<DmcColor> &colors();
DmcColor nearestColor(const QColor &color);
bool codeComesBefore(const QString &leftCode, const QString &rightCode);
}
