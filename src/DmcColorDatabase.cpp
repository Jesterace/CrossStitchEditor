#include "DmcColorDatabase.h"

#include <algorithm>
#include <limits>

#include <QFile>
#include <QStringList>
#include <QTextStream>

namespace {
QString normalizedHex(const QString &hex)
{
    const QColor color(hex.trimmed());
    if (!color.isValid()) {
        return QString();
    }

    return color.name(QColor::HexRgb).toUpper();
}

int rgbDistanceSquared(const QColor &left, const QColor &right)
{
    const int redDelta = left.red() - right.red();
    const int greenDelta = left.green() - right.green();
    const int blueDelta = left.blue() - right.blue();
    return redDelta * redDelta + greenDelta * greenDelta + blueDelta * blueDelta;
}

bool numericDmcCodeValue(const QString &code, int &value)
{
    bool ok = false;
    value = code.toInt(&ok);
    return ok;
}

int specialDmcCodeOrder(const QString &code)
{
    if (code.compare(QStringLiteral("B5200"), Qt::CaseInsensitive) == 0) {
        return 0;
    }
    if (code.compare(QStringLiteral("Blanc"), Qt::CaseInsensitive) == 0
        || code.compare(QStringLiteral("White"), Qt::CaseInsensitive) == 0) {
        return 1;
    }
    if (code.compare(QStringLiteral("Ecru"), Qt::CaseInsensitive) == 0) {
        return 2;
    }

    return -1;
}

int dmcCodeBucket(const QString &code)
{
    int number = 0;
    if (numericDmcCodeValue(code, number)) {
        return 0;
    }

    return specialDmcCodeOrder(code) >= 0 ? 1 : 2;
}

bool dmcCodeComesBefore(const QString &leftCode, const QString &rightCode)
{
    const int leftBucket = dmcCodeBucket(leftCode);
    const int rightBucket = dmcCodeBucket(rightCode);
    if (leftBucket != rightBucket) {
        return leftBucket < rightBucket;
    }

    if (leftBucket == 0) {
        int leftNumber = 0;
        int rightNumber = 0;
        numericDmcCodeValue(leftCode, leftNumber);
        numericDmcCodeValue(rightCode, rightNumber);
        if (leftNumber != rightNumber) {
            return leftNumber < rightNumber;
        }

        return leftCode < rightCode;
    }

    if (leftBucket == 1) {
        const int leftSpecialOrder = specialDmcCodeOrder(leftCode);
        const int rightSpecialOrder = specialDmcCodeOrder(rightCode);
        if (leftSpecialOrder != rightSpecialOrder) {
            return leftSpecialOrder < rightSpecialOrder;
        }
    }

    return QString::compare(leftCode, rightCode, Qt::CaseInsensitive) < 0;
}

bool dmcCodeComesBefore(const DmcColor &left, const DmcColor &right)
{
    return dmcCodeComesBefore(left.code, right.code);
}

QVector<DmcColor> readColorsFromFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    QVector<DmcColor> colors;
    QTextStream stream(&file);
    bool firstLine = true;

    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty()) {
            continue;
        }

        const QStringList columns = line.split('\t');
        if (columns.size() < 3) {
            continue;
        }

        if (firstLine && columns[0].compare("code", Qt::CaseInsensitive) == 0) {
            firstLine = false;
            continue;
        }
        firstLine = false;

        const QString code = columns[0].trimmed();
        const QString name = columns[1].trimmed();
        const QString hex = normalizedHex(columns[2]);

        if (code.isEmpty() || name.isEmpty() || hex.isEmpty()) {
            continue;
        }

        colors.append({code, name, hex});
    }

    return colors;
}

void sortColors(QVector<DmcColor> &colors)
{
    std::sort(colors.begin(), colors.end(), [](const DmcColor &left, const DmcColor &right) {
        return dmcCodeComesBefore(left, right);
    });
}

QVector<DmcColor> loadColors()
{
    QVector<DmcColor> resourceColors = readColorsFromFile(":/data/dmc_colors.tsv");
    if (!resourceColors.isEmpty()) {
        sortColors(resourceColors);
        return resourceColors;
    }

    QVector<DmcColor> fileColors = readColorsFromFile("data/dmc_colors.tsv");
    sortColors(fileColors);
    return fileColors;
}
}

const QVector<DmcColor> &DmcColorDatabase::colors()
{
    static const QVector<DmcColor> loadedColors = loadColors();
    return loadedColors;
}

DmcColor DmcColorDatabase::nearestColor(const QColor &color)
{
    if (!color.isValid()) {
        return {};
    }

    DmcColor bestColor;
    int bestDistance = std::numeric_limits<int>::max();

    for (const DmcColor &dmcColor : colors()) {
        const QColor candidate(dmcColor.hex);
        if (!candidate.isValid()) {
            continue;
        }

        const int distance = rgbDistanceSquared(color, candidate);
        if (bestColor.code.isEmpty() || distance < bestDistance) {
            bestColor = dmcColor;
            bestDistance = distance;
        }
    }

    return bestColor;
}

bool DmcColorDatabase::codeComesBefore(const QString &leftCode, const QString &rightCode)
{
    return dmcCodeComesBefore(leftCode, rightCode);
}
