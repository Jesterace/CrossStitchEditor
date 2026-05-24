#include "PdfExporter.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPen>
#include <QPrinter>
#include <QRectF>
#include <QSet>
#include <QStringList>

namespace {
constexpr qreal PdfMarginInches = 0.35;
constexpr int PdfResolution = 300;
constexpr qreal MaxChartCellSize = 42.0;
constexpr qreal PatternKeeperCellSize = 30.0;

struct LegendEntry {
    QString code;
    QString name;
    QString symbol;
    QColor color;
    int stitches = 0;
};

QString normalizedHex(const QString &hex)
{
    const QColor color(hex.trimmed());
    if (!color.isValid()) {
        return QString();
    }

    return color.name(QColor::HexRgb).toUpper();
}

QString normalizedHex(const QColor &color)
{
    if (!color.isValid()) {
        return QString();
    }

    return color.name(QColor::HexRgb).toUpper();
}

QColor chartTextColor(const QColor &color)
{
    const int brightness = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    return brightness > 130 ? QColor("#111827") : QColor(Qt::white);
}

int dmcCodeBucket(const QString &code)
{
    bool isNumeric = false;
    code.toInt(&isNumeric);
    if (isNumeric) {
        return 0;
    }

    if (code.compare(QStringLiteral("B5200"), Qt::CaseInsensitive) == 0
        || code.compare(QStringLiteral("Blanc"), Qt::CaseInsensitive) == 0
        || code.compare(QStringLiteral("White"), Qt::CaseInsensitive) == 0
        || code.compare(QStringLiteral("Ecru"), Qt::CaseInsensitive) == 0) {
        return 1;
    }

    return 2;
}

int dmcCodeNumber(const QString &code)
{
    bool isNumeric = false;
    const int value = code.toInt(&isNumeric);
    if (isNumeric) {
        return value;
    }

    if (code.compare(QStringLiteral("B5200"), Qt::CaseInsensitive) == 0) {
        return 5200;
    }
    if (code.compare(QStringLiteral("Blanc"), Qt::CaseInsensitive) == 0
        || code.compare(QStringLiteral("White"), Qt::CaseInsensitive) == 0) {
        return 5201;
    }
    if (code.compare(QStringLiteral("Ecru"), Qt::CaseInsensitive) == 0) {
        return 5202;
    }

    return std::numeric_limits<int>::max();
}

bool legendEntryLessThan(const LegendEntry &left, const LegendEntry &right)
{
    const int leftBucket = dmcCodeBucket(left.code);
    const int rightBucket = dmcCodeBucket(right.code);
    if (leftBucket != rightBucket) {
        return leftBucket < rightBucket;
    }

    const int leftNumber = dmcCodeNumber(left.code);
    const int rightNumber = dmcCodeNumber(right.code);
    if (leftNumber != rightNumber) {
        return leftNumber < rightNumber;
    }

    const int codeCompare = QString::compare(left.code, right.code, Qt::CaseInsensitive);
    if (codeCompare != 0) {
        return codeCompare < 0;
    }

    return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
}

int totalStitchedCells(const StitchCanvas::PatternSnapshot &snapshot)
{
    int total = 0;
    for (const QColor &cellColor : snapshot.cells) {
        if (cellColor.isValid()) {
            ++total;
        }
    }

    return total;
}

QVector<LegendEntry> buildLegendEntries(
    const StitchCanvas::PatternSnapshot &snapshot,
    const QVector<PdfPaletteEntry> &palette
)
{
    QHash<QString, int> countsByHex;
    for (const QColor &cellColor : snapshot.cells) {
        const QString hex = normalizedHex(cellColor);
        if (!hex.isEmpty()) {
            countsByHex[hex] += 1;
        }
    }

    QVector<LegendEntry> entries;
    QSet<QString> addedHexes;

    for (const PdfPaletteEntry &paletteEntry : palette) {
        const QString hex = normalizedHex(paletteEntry.hex);
        if (hex.isEmpty() || addedHexes.contains(hex) || !countsByHex.contains(hex)) {
            continue;
        }

        LegendEntry entry;
        entry.code = paletteEntry.code;
        entry.name = paletteEntry.name;
        entry.symbol = paletteEntry.symbol.isEmpty() ? QStringLiteral("?") : paletteEntry.symbol;
        entry.color = QColor(hex);
        entry.stitches = countsByHex.value(hex);
        entries.append(entry);
        addedHexes.insert(hex);
    }

    for (auto it = countsByHex.cbegin(); it != countsByHex.cend(); ++it) {
        if (addedHexes.contains(it.key())) {
            continue;
        }

        LegendEntry entry;
        entry.code = it.key();
        entry.name = QStringLiteral("Unlisted color");
        entry.symbol = QStringLiteral("?");
        entry.color = QColor(it.key());
        entry.stitches = it.value();
        entries.append(entry);
    }

    std::sort(entries.begin(), entries.end(), legendEntryLessThan);
    return entries;
}

QHash<QString, LegendEntry> legendByHex(const QVector<LegendEntry> &legendEntries)
{
    QHash<QString, LegendEntry> lookup;
    for (const LegendEntry &entry : legendEntries) {
        lookup.insert(normalizedHex(entry.color), entry);
    }

    return lookup;
}

QString inchesText(int width, int height, int fabricCount)
{
    return QStringLiteral("%1 x %2 in")
        .arg(static_cast<double>(width) / static_cast<double>(fabricCount), 0, 'f', 2)
        .arg(static_cast<double>(height) / static_cast<double>(fabricCount), 0, 'f', 2);
}

void drawFooter(
    QPainter &painter,
    const QRectF &pageRect,
    const QString &appVersion,
    int pageNumber,
    const QString &leftText = QString()
)
{
    QFont footerFont = painter.font();
    footerFont.setPointSize(8);
    footerFont.setBold(false);
    painter.setFont(footerFont);
    painter.setPen(QColor("#4b5563"));

    const QFontMetricsF metrics(footerFont);
    const qreal footerHeight = metrics.height() * 1.5;
    const QRectF footerRect(pageRect.left(), pageRect.bottom() - footerHeight, pageRect.width(), footerHeight);

    painter.drawText(footerRect, Qt::AlignLeft | Qt::AlignVCenter, leftText);
    painter.drawText(
        footerRect,
        Qt::AlignRight | Qt::AlignVCenter,
        QStringLiteral("CrossStitchEditor %1 | Page %2").arg(appVersion).arg(pageNumber)
    );
}

bool exportPatternKeeperPattern(
    const QString &filePath,
    const QString &title,
    const QString &appVersion,
    const StitchCanvas::PatternSnapshot &snapshot,
    const QVector<PdfPaletteEntry> &palette,
    QString *errorMessage
)
{
    if (!snapshot.isValid()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("There is no valid pattern to export.");
        }
        return false;
    }

    const QVector<LegendEntry> legendEntries = buildLegendEntries(snapshot, palette);
    const QHash<QString, LegendEntry> legendLookup = legendByHex(legendEntries);
    const int stitchedCount = totalStitchedCells(snapshot);

    QPrinter printer(QPrinter::HighResolution);
    printer.setResolution(PdfResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(filePath);
    printer.setPageSize(QPageSize(QPageSize::A4));
    printer.setPageOrientation(snapshot.width > snapshot.height ? QPageLayout::Landscape : QPageLayout::Portrait);
    printer.setPageMargins(QMarginsF(PdfMarginInches, PdfMarginInches, PdfMarginInches, PdfMarginInches), QPageLayout::Inch);
    printer.setCreator(QStringLiteral("CrossStitchEditor %1").arg(appVersion));
    printer.setDocName(title + QStringLiteral(" - Pattern Keeper"));

    QPainter painter;
    if (!painter.begin(&printer)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Could not create the Pattern Keeper PDF file.");
        }
        return false;
    }

    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF pageRect(printer.pageLayout().paintRectPixels(printer.resolution()));

    QFont titleFont = painter.font();
    titleFont.setPointSize(17);
    titleFont.setBold(true);

    QFont bodyFont = painter.font();
    bodyFont.setPointSize(9);
    bodyFont.setBold(false);

    QFont boldFont = bodyFont;
    boldFont.setBold(true);

    const QFontMetricsF titleMetrics(titleFont);
    const QFontMetricsF bodyMetrics(bodyFont);
    const qreal footerReserve = bodyMetrics.height() * 2.4;
    const qreal headerHeight = titleMetrics.height() * 1.35 + bodyMetrics.height() * 3.65;
    const qreal chartLabelTop = pageRect.top() + headerHeight;

    QFont numberFont = bodyFont;
    numberFont.setPointSize(8);
    numberFont.setBold(true);
    const QFontMetricsF numberMetrics(numberFont);
    const qreal topLabelGutter = numberMetrics.height() * 1.35;
    const qreal leftLabelGutter = qMax(
        numberMetrics.horizontalAdvance(QString::number(qMax(snapshot.width, snapshot.height))) + numberMetrics.height(),
        bodyMetrics.horizontalAdvance(QStringLiteral("0000"))
    );

    const qreal chartAreaWidth = qMax<qreal>(1.0, pageRect.width() - leftLabelGutter);
    const qreal chartAreaHeight = qMax<qreal>(1.0, pageRect.bottom() - chartLabelTop - topLabelGutter - footerReserve);
    const int columnsPerPage = qMax(1, static_cast<int>(std::floor(chartAreaWidth / PatternKeeperCellSize)));
    const int rowsPerPage = qMax(1, static_cast<int>(std::floor(chartAreaHeight / PatternKeeperCellSize)));

    auto drawPatternKeeperHeader = [&](const QString &subtitle, int pageNumber) -> qreal {
        painter.fillRect(pageRect, Qt::white);

        qreal y = pageRect.top();
        painter.setFont(titleFont);
        painter.setPen(Qt::black);
        painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), titleMetrics.height() * 1.35),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         title);
        y += titleMetrics.height() * 1.35;

        painter.setFont(boldFont);
        painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), bodyMetrics.height() * 1.25),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         subtitle);
        y += bodyMetrics.height() * 1.35;

        painter.setFont(bodyFont);
        painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), bodyMetrics.height() * 1.25),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("%1 x %2 stitches | %3 stitched | %4 colors")
                             .arg(snapshot.width)
                             .arg(snapshot.height)
                             .arg(stitchedCount)
                             .arg(legendEntries.size()));
        y += bodyMetrics.height() * 1.45;

        QPen separatorPen(QColor("#6b7280"));
        separatorPen.setWidthF(1.0);
        painter.setPen(separatorPen);
        painter.drawLine(QPointF(pageRect.left(), y), QPointF(pageRect.right(), y));

        drawFooter(painter, pageRect, appVersion, pageNumber, QStringLiteral("Pattern Keeper starter export"));
        return y + bodyMetrics.height() * 0.85;
    };

    auto drawChartTile = [&](int pageNumber, int columnStart, int rowStart, int tileColumns, int tileRows) {
        const int columnEnd = columnStart + tileColumns;
        const int rowEnd = rowStart + tileRows;
        const QString subtitle = QStringLiteral("Pattern Keeper symbol chart | Columns %1-%2, rows %3-%4")
            .arg(columnStart + 1)
            .arg(columnEnd)
            .arg(rowStart + 1)
            .arg(rowEnd);
        const qreal labelTop = drawPatternKeeperHeader(subtitle, pageNumber);
        const qreal cellSize = qMin(PatternKeeperCellSize, qMin(chartAreaWidth / tileColumns, chartAreaHeight / tileRows));
        const QSizeF chartSize(cellSize * tileColumns, cellSize * tileRows);
        const QRectF chartRect(
            pageRect.left() + leftLabelGutter + (chartAreaWidth - chartSize.width()) / 2.0,
            labelTop + topLabelGutter,
            chartSize.width(),
            chartSize.height()
        );

        painter.fillRect(chartRect, Qt::white);

        QPen gridPen(QColor("#9ca3af"));
        gridPen.setWidthF(qMax<qreal>(0.7, cellSize * 0.025));
        painter.setPen(gridPen);
        for (int column = 0; column <= tileColumns; ++column) {
            const qreal lineX = chartRect.left() + column * cellSize;
            painter.drawLine(QPointF(lineX, chartRect.top()), QPointF(lineX, chartRect.bottom()));
        }
        for (int row = 0; row <= tileRows; ++row) {
            const qreal lineY = chartRect.top() + row * cellSize;
            painter.drawLine(QPointF(chartRect.left(), lineY), QPointF(chartRect.right(), lineY));
        }

        QPen majorGridPen(QColor("#111827"));
        majorGridPen.setWidthF(qMax<qreal>(1.4, cellSize * 0.06));
        painter.setPen(majorGridPen);
        for (int globalColumn = columnStart; globalColumn <= columnEnd; ++globalColumn) {
            if (globalColumn % 10 != 0) {
                continue;
            }

            const qreal lineX = chartRect.left() + (globalColumn - columnStart) * cellSize;
            painter.drawLine(QPointF(lineX, chartRect.top()), QPointF(lineX, chartRect.bottom()));
        }
        for (int globalRow = rowStart; globalRow <= rowEnd; ++globalRow) {
            if (globalRow % 10 != 0) {
                continue;
            }

            const qreal lineY = chartRect.top() + (globalRow - rowStart) * cellSize;
            painter.drawLine(QPointF(chartRect.left(), lineY), QPointF(chartRect.right(), lineY));
        }

        QPen centerPen(QColor("#b91c1c"));
        centerPen.setWidthF(qMax<qreal>(1.6, cellSize * 0.07));
        painter.setPen(centerPen);
        const qreal centerColumn = static_cast<qreal>(snapshot.width) / 2.0;
        const qreal centerRow = static_cast<qreal>(snapshot.height) / 2.0;
        if (centerColumn >= columnStart && centerColumn <= columnEnd) {
            const qreal centerX = chartRect.left() + (centerColumn - columnStart) * cellSize;
            painter.drawLine(QPointF(centerX, chartRect.top()), QPointF(centerX, chartRect.bottom()));
        }
        if (centerRow >= rowStart && centerRow <= rowEnd) {
            const qreal centerY = chartRect.top() + (centerRow - rowStart) * cellSize;
            painter.drawLine(QPointF(chartRect.left(), centerY), QPointF(chartRect.right(), centerY));
        }

        painter.setFont(numberFont);
        painter.setPen(Qt::black);
        const qreal numberPadding = qMax<qreal>(2.0, cellSize * 0.16);
        int firstColumnLabel = ((columnStart + 9) / 10) * 10;
        if (firstColumnLabel == 0) {
            firstColumnLabel = 10;
        }
        for (int globalColumn = firstColumnLabel; globalColumn <= columnEnd; globalColumn += 10) {
            const QString label = QString::number(globalColumn);
            const qreal lineX = chartRect.left() + (globalColumn - columnStart) * cellSize;
            const qreal labelWidth = numberMetrics.horizontalAdvance(label) + numberPadding * 2.0;
            painter.drawText(QRectF(lineX - labelWidth / 2.0,
                                    labelTop,
                                    labelWidth,
                                    topLabelGutter * 0.85),
                             Qt::AlignHCenter | Qt::AlignBottom,
                             label);
        }

        int firstRowLabel = ((rowStart + 9) / 10) * 10;
        if (firstRowLabel == 0) {
            firstRowLabel = 10;
        }
        for (int globalRow = firstRowLabel; globalRow <= rowEnd; globalRow += 10) {
            const QString label = QString::number(globalRow);
            const qreal lineY = chartRect.top() + (globalRow - rowStart) * cellSize;
            painter.drawText(QRectF(pageRect.left(),
                                    lineY - numberMetrics.height() / 2.0,
                                    chartRect.left() - pageRect.left() - cellSize * 0.25,
                                    numberMetrics.height()),
                             Qt::AlignRight | Qt::AlignVCenter,
                             label);
        }

        QFont symbolFont = bodyFont;
        symbolFont.setBold(true);
        for (int row = 0; row < tileRows; ++row) {
            for (int column = 0; column < tileColumns; ++column) {
                const int globalColumn = columnStart + column;
                const int globalRow = rowStart + row;
                const QColor cellColor = snapshot.cells[globalRow * snapshot.width + globalColumn];
                if (!cellColor.isValid()) {
                    continue;
                }

                const LegendEntry entry = legendLookup.value(normalizedHex(cellColor));
                if (entry.symbol.isEmpty()) {
                    continue;
                }

                int symbolPixels = qMax(9, static_cast<int>(std::floor(cellSize * 0.72)));
                if (entry.symbol.size() > 1) {
                    symbolPixels = qMax(8, static_cast<int>(std::floor(cellSize * 0.54)));
                }

                symbolFont.setPixelSize(qMin(symbolPixels, 72));
                painter.setFont(symbolFont);
                painter.setPen(Qt::black);

                const qreal pad = qMax<qreal>(1.0, cellSize / 8.0);
                const QRectF cellRect(
                    chartRect.left() + column * cellSize,
                    chartRect.top() + row * cellSize,
                    cellSize,
                    cellSize
                );
                painter.drawText(cellRect.adjusted(pad, pad, -pad, -pad), Qt::AlignCenter, entry.symbol);
            }
        }
    };

    auto drawLegendPage = [&](int startIndex, int pageNumber) -> int {
        qreal y = drawPatternKeeperHeader(QStringLiteral("Pattern Keeper thread key"), pageNumber);

        if (legendEntries.isEmpty()) {
            painter.setFont(bodyFont);
            painter.setPen(Qt::black);
            painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), bodyMetrics.height() * 2.0),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("No stitched colors were found."));
            return startIndex;
        }

        const qreal tableX = pageRect.left();
        const qreal tableWidth = pageRect.width();
        const qreal headerHeight = bodyMetrics.height() * 1.6;
        const qreal rowHeight = bodyMetrics.height() * 2.35;
        const qreal symbolWidth = tableWidth * 0.16;
        const qreal codeWidth = tableWidth * 0.18;
        const qreal stitchWidth = tableWidth * 0.15;
        const qreal nameWidth = tableWidth - symbolWidth - codeWidth - stitchWidth;
        const int rowsPerPage = qMax(1, static_cast<int>(std::floor((pageRect.bottom() - y - headerHeight - footerReserve) / rowHeight)));

        painter.fillRect(QRectF(tableX, y, tableWidth, headerHeight), QColor("#e5e7eb"));
        painter.setPen(Qt::black);
        painter.drawRect(QRectF(tableX, y, tableWidth, headerHeight));
        painter.setFont(boldFont);
        painter.drawText(QRectF(tableX + 8, y, symbolWidth - 16, headerHeight), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Symbol"));
        painter.drawText(QRectF(tableX + symbolWidth + 8, y, codeWidth - 16, headerHeight), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("DMC"));
        painter.drawText(QRectF(tableX + symbolWidth + codeWidth + 8, y, nameWidth - 16, headerHeight), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Color name"));
        painter.drawText(QRectF(tableX + symbolWidth + codeWidth + nameWidth + 8, y, stitchWidth - 16, headerHeight), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("Stitches"));

        y += headerHeight;
        int nextIndex = startIndex;
        const QFontMetricsF bodyFontMetrics(bodyFont);
        for (int row = 0; row < rowsPerPage && nextIndex < legendEntries.size(); ++row, ++nextIndex) {
            const LegendEntry &entry = legendEntries[nextIndex];
            const QRectF rowRect(tableX, y, tableWidth, rowHeight);
            painter.fillRect(rowRect, row % 2 == 0 ? QColor("#ffffff") : QColor("#f9fafb"));
            painter.setPen(QColor("#9ca3af"));
            painter.drawRect(rowRect);

            QFont legendSymbolFont = bodyFont;
            legendSymbolFont.setBold(true);
            legendSymbolFont.setPixelSize(qBound(12, static_cast<int>(rowHeight * 0.42), 36));
            painter.setFont(legendSymbolFont);
            painter.setPen(Qt::black);
            painter.drawText(QRectF(tableX + 8, y, symbolWidth - 16, rowHeight), Qt::AlignLeft | Qt::AlignVCenter, entry.symbol);

            painter.setFont(bodyFont);
            painter.drawText(QRectF(tableX + symbolWidth + 8, y, codeWidth - 16, rowHeight), Qt::AlignLeft | Qt::AlignVCenter, entry.code);
            painter.drawText(QRectF(tableX + symbolWidth + codeWidth + 8, y, nameWidth - 16, rowHeight),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             bodyFontMetrics.elidedText(entry.name, Qt::ElideRight, static_cast<int>(nameWidth - 16)));
            painter.drawText(QRectF(tableX + symbolWidth + codeWidth + nameWidth + 8, y, stitchWidth - 16, rowHeight),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(entry.stitches));
            y += rowHeight;
        }

        painter.setFont(bodyFont);
        painter.setPen(Qt::black);
        painter.drawText(QRectF(pageRect.left(), pageRect.bottom() - footerReserve, pageRect.width(), bodyMetrics.height() * 1.2),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Legend entries %1-%2 of %3")
                             .arg(startIndex + 1)
                             .arg(nextIndex)
                             .arg(legendEntries.size()));
        return nextIndex;
    };

    int pageNumber = 1;
    bool firstPage = true;
    for (int rowStart = 0; rowStart < snapshot.height; rowStart += rowsPerPage) {
        const int tileRows = qMin(rowsPerPage, snapshot.height - rowStart);
        for (int columnStart = 0; columnStart < snapshot.width; columnStart += columnsPerPage) {
            const int tileColumns = qMin(columnsPerPage, snapshot.width - columnStart);
            if (!firstPage) {
                printer.newPage();
                ++pageNumber;
            }
            firstPage = false;
            drawChartTile(pageNumber, columnStart, rowStart, tileColumns, tileRows);
        }
    }

    if (legendEntries.isEmpty()) {
        printer.newPage();
        ++pageNumber;
        drawLegendPage(0, pageNumber);
    } else {
        int legendIndex = 0;
        while (legendIndex < legendEntries.size()) {
            printer.newPage();
            ++pageNumber;
            legendIndex = drawLegendPage(legendIndex, pageNumber);
        }
    }

    painter.end();
    return true;
}
}

bool PdfExporter::exportPattern(
    const QString &filePath,
    const QString &title,
    const QString &appVersion,
    const StitchCanvas::PatternSnapshot &snapshot,
    const QVector<PdfPaletteEntry> &palette,
    PdfExportMode mode,
    QString *errorMessage
)
{
    if (!snapshot.isValid()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("There is no valid pattern to export.");
        }
        return false;
    }

    if (mode == PdfExportMode::PatternKeeper) {
        return exportPatternKeeperPattern(filePath, title, appVersion, snapshot, palette, errorMessage);
    }

    const QVector<LegendEntry> legendEntries = buildLegendEntries(snapshot, palette);
    const QHash<QString, LegendEntry> legendLookup = legendByHex(legendEntries);
    const int stitchedCount = totalStitchedCells(snapshot);
    const int emptyCount = snapshot.width * snapshot.height - stitchedCount;

    QPrinter printer(QPrinter::HighResolution);
    printer.setResolution(PdfResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(filePath);
    printer.setPageSize(QPageSize(QPageSize::A4));
    printer.setPageOrientation(snapshot.width > snapshot.height ? QPageLayout::Landscape : QPageLayout::Portrait);
    printer.setPageMargins(QMarginsF(PdfMarginInches, PdfMarginInches, PdfMarginInches, PdfMarginInches), QPageLayout::Inch);
    printer.setCreator(QStringLiteral("CrossStitchEditor %1").arg(appVersion));
    printer.setDocName(title);

    QPainter painter;
    if (!painter.begin(&printer)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Could not create the PDF file.");
        }
        return false;
    }

    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF pageRect(printer.pageLayout().paintRectPixels(printer.resolution()));

    QFont titleFont = painter.font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);

    QFont subtitleFont = painter.font();
    subtitleFont.setPointSize(9);
    subtitleFont.setBold(false);

    QFont panelHeadingFont = painter.font();
    panelHeadingFont.setPointSize(10);
    panelHeadingFont.setBold(true);

    QFont panelBodyFont = painter.font();
    panelBodyFont.setPointSize(9);
    panelBodyFont.setBold(false);

    const QFontMetricsF titleMetrics(titleFont);
    const QFontMetricsF subtitleMetrics(subtitleFont);
    const QFontMetricsF panelHeadingMetrics(panelHeadingFont);
    const QFontMetricsF panelBodyMetrics(panelBodyFont);

    const qreal titleHeight = titleMetrics.height() * 1.35 + subtitleMetrics.height() * 1.25;
    const qreal panelPaddingX = panelBodyMetrics.height() * 0.8;
    const qreal panelPaddingY = panelBodyMetrics.height() * 0.65;
    const qreal panelGap = panelBodyMetrics.height() * 1.15;
    const qreal headingBodyGap = panelBodyMetrics.height() * 0.35;
    const qreal panelGridGap = panelBodyMetrics.height() * 2.4;
    const qreal panelWidth = (pageRect.width() - panelGap) / 2.0;

    const QStringList summaryLines = {
        QStringLiteral("Grid: %1 x %2 stitches").arg(snapshot.width).arg(snapshot.height),
        QStringLiteral("Total stitched: %1").arg(stitchedCount),
        QStringLiteral("Unstitched cells: %1").arg(emptyCount),
        QStringLiteral("Color count: %1").arg(legendEntries.size())
    };

    const qreal summaryPanelHeight = panelPaddingY * 2.0
        + panelHeadingMetrics.height()
        + headingBodyGap
        + panelBodyMetrics.height() * 1.25 * summaryLines.size();
    const qreal fabricPanelHeight = panelPaddingY * 2.0
        + panelHeadingMetrics.height()
        + headingBodyGap
        + panelBodyMetrics.height() * 2.8;
    const qreal panelHeight = qMax(summaryPanelHeight, fabricPanelHeight);

    const QRectF titleRect(pageRect.left(), pageRect.top(), pageRect.width(), titleHeight);
    const qreal panelTop = titleRect.bottom() + panelBodyMetrics.height() * 0.8;
    const QRectF summaryPanelRect(pageRect.left(), panelTop, panelWidth, panelHeight);
    const QRectF fabricPanelRect(pageRect.left() + panelWidth + panelGap, panelTop, panelWidth, panelHeight);
    const qreal chartLabelTop = summaryPanelRect.bottom() + panelGridGap;

    auto drawInfoPanel = [&](const QRectF &rect, const QString &heading, const QStringList &lines) {
        painter.fillRect(rect, QColor("#f6f6f6"));
        painter.setPen(QColor("#b9b9b9"));
        painter.drawRect(rect);

        const QRectF contentRect = rect.adjusted(panelPaddingX, panelPaddingY, -panelPaddingX, -panelPaddingY);
        qreal y = contentRect.top();

        painter.setFont(panelHeadingFont);
        painter.setPen(QColor("#111827"));
        painter.drawText(QRectF(contentRect.left(), y, contentRect.width(), panelHeadingMetrics.height()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         heading);

        y += panelHeadingMetrics.height() + headingBodyGap;
        painter.setFont(panelBodyFont);
        for (const QString &line : lines) {
            painter.drawText(QRectF(contentRect.left(), y, contentRect.width(), panelBodyMetrics.height() * 1.2),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             line);
            y += panelBodyMetrics.height() * 1.25;
        }
    };

    auto drawFabricPanel = [&]() {
        painter.fillRect(fabricPanelRect, QColor("#f6f6f6"));
        painter.setPen(QColor("#b9b9b9"));
        painter.drawRect(fabricPanelRect);

        const QRectF contentRect = fabricPanelRect.adjusted(panelPaddingX, panelPaddingY, -panelPaddingX, -panelPaddingY);
        painter.setFont(panelHeadingFont);
        painter.setPen(QColor("#111827"));
        painter.drawText(QRectF(contentRect.left(), contentRect.top(), contentRect.width(), panelHeadingMetrics.height()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Finished sizes"));

        const qreal boxesTop = contentRect.top() + panelHeadingMetrics.height() + headingBodyGap;
        const qreal boxGap = panelBodyMetrics.height() * 0.35;
        const qreal boxWidth = (contentRect.width() - boxGap * 2.0) / 3.0;
        const qreal boxHeight = qMax(panelBodyMetrics.height() * 2.0, contentRect.bottom() - boxesTop);
        const QVector<int> fabricCounts = {14, 16, 18};

        for (int index = 0; index < fabricCounts.size(); ++index) {
            const int fabricCount = fabricCounts[index];
            const QRectF boxRect(
                contentRect.left() + index * (boxWidth + boxGap),
                boxesTop,
                boxWidth,
                boxHeight
            );

            painter.fillRect(boxRect, Qt::white);
            painter.setPen(QColor("#c7c7c7"));
            painter.drawRect(boxRect);

            QFont countFont = panelBodyFont;
            countFont.setBold(true);
            painter.setFont(countFont);
            painter.setPen(QColor("#111827"));
            painter.drawText(boxRect.adjusted(8, 4, -8, -boxRect.height() / 2.0),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("%1ct Aida").arg(fabricCount));

            painter.setFont(panelBodyFont);
            painter.drawText(boxRect.adjusted(8, boxRect.height() / 2.0 - 4, -8, -4),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             inchesText(snapshot.width, snapshot.height, fabricCount));
        }
    };

    auto drawHeader = [&]() {
        painter.fillRect(pageRect, Qt::white);

        painter.setFont(titleFont);
        painter.setPen(QColor("#111827"));
        painter.drawText(QRectF(titleRect.left(), titleRect.top(), titleRect.width(), titleMetrics.height() * 1.35),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         title);

        painter.setFont(subtitleFont);
        painter.setPen(QColor("#4b5563"));
        painter.drawText(QRectF(titleRect.left(),
                                titleRect.top() + titleMetrics.height() * 1.35,
                                titleRect.width(),
                                subtitleMetrics.height() * 1.25),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Cross-stitch chart generated by CrossStitchEditor %1").arg(appVersion));

        drawInfoPanel(summaryPanelRect, QStringLiteral("Pattern"), summaryLines);
        drawFabricPanel();
    };

    auto drawChartPage = [&](int pageNumber) {
        drawHeader();

        const qreal footerReserve = panelBodyMetrics.height() * 2.4;
        const qreal chartNumberFontSize = 8.0;

        QFont numberFont = panelBodyFont;
        numberFont.setPointSizeF(chartNumberFontSize);
        numberFont.setBold(false);
        const QFontMetricsF numberMetrics(numberFont);

        const qreal topLabelGutter = numberMetrics.height() * 1.35;
        const qreal leftLabelGutter = qMax(numberMetrics.horizontalAdvance(QString::number(qMax(snapshot.width, snapshot.height))) + numberMetrics.height(),
                                          panelBodyMetrics.horizontalAdvance(QStringLiteral("0000")));
        const qreal chartAreaWidth = pageRect.width() - leftLabelGutter;
        const qreal chartAreaHeight = pageRect.bottom() - chartLabelTop - topLabelGutter - footerReserve;
        const qreal fitCellSize = qMin(chartAreaWidth / snapshot.width, chartAreaHeight / snapshot.height);
        const qreal cellSize = qMax<qreal>(1.0, qMin(fitCellSize, MaxChartCellSize));
        const QSizeF chartSize(cellSize * snapshot.width, cellSize * snapshot.height);
        const QRectF chartRect(
            pageRect.left() + leftLabelGutter + (chartAreaWidth - chartSize.width()) / 2.0,
            chartLabelTop + topLabelGutter,
            chartSize.width(),
            chartSize.height()
        );

        painter.fillRect(chartRect, Qt::white);

        for (int row = 0; row < snapshot.height; ++row) {
            for (int column = 0; column < snapshot.width; ++column) {
                const QColor cellColor = snapshot.cells[row * snapshot.width + column];
                if (!cellColor.isValid()) {
                    continue;
                }

                const QRectF cellRect(
                    chartRect.left() + column * cellSize,
                    chartRect.top() + row * cellSize,
                    cellSize,
                    cellSize
                );
                painter.fillRect(cellRect, cellColor);
            }
        }

        QPen gridPen(QColor("#bfc5cc"));
        gridPen.setWidthF(qMax<qreal>(0.45, cellSize * 0.024));
        painter.setPen(gridPen);
        for (int column = 0; column <= snapshot.width; ++column) {
            const qreal lineX = chartRect.left() + column * cellSize;
            painter.drawLine(QPointF(lineX, chartRect.top()), QPointF(lineX, chartRect.bottom()));
        }
        for (int row = 0; row <= snapshot.height; ++row) {
            const qreal lineY = chartRect.top() + row * cellSize;
            painter.drawLine(QPointF(chartRect.left(), lineY), QPointF(chartRect.right(), lineY));
        }

        QPen majorGridPen(QColor("#505050"));
        majorGridPen.setWidthF(qMax<qreal>(1.1, cellSize * 0.055));
        painter.setPen(majorGridPen);
        for (int column = 0; column <= snapshot.width; column += 10) {
            const qreal lineX = chartRect.left() + column * cellSize;
            painter.drawLine(QPointF(lineX, chartRect.top()), QPointF(lineX, chartRect.bottom()));
        }
        for (int row = 0; row <= snapshot.height; row += 10) {
            const qreal lineY = chartRect.top() + row * cellSize;
            painter.drawLine(QPointF(chartRect.left(), lineY), QPointF(chartRect.right(), lineY));
        }

        QPen centerPen(QColor("#dc2626"));
        centerPen.setWidthF(qMax<qreal>(1.5, cellSize * 0.08));
        painter.setPen(centerPen);
        const qreal centerX = chartRect.left() + (snapshot.width * cellSize) / 2.0;
        const qreal centerY = chartRect.top() + (snapshot.height * cellSize) / 2.0;
        painter.drawLine(QPointF(centerX, chartRect.top()), QPointF(centerX, chartRect.bottom()));
        painter.drawLine(QPointF(chartRect.left(), centerY), QPointF(chartRect.right(), centerY));

        painter.setFont(numberFont);
        painter.setPen(QColor("#111827"));
        const qreal numberPadding = qMax<qreal>(2.0, cellSize * 0.16);

        for (int column = 10; column <= snapshot.width; column += 10) {
            const QString label = QString::number(column);
            const qreal lineX = chartRect.left() + column * cellSize;
            const qreal labelWidth = numberMetrics.horizontalAdvance(label) + numberPadding * 2.0;
            painter.drawText(QRectF(lineX - labelWidth / 2.0,
                                    chartLabelTop,
                                    labelWidth,
                                    topLabelGutter * 0.85),
                             Qt::AlignHCenter | Qt::AlignBottom,
                             label);
        }

        for (int row = 10; row <= snapshot.height; row += 10) {
            const QString label = QString::number(row);
            const qreal lineY = chartRect.top() + row * cellSize;
            painter.drawText(QRectF(pageRect.left(),
                                    lineY - numberMetrics.height() / 2.0,
                                    chartRect.left() - pageRect.left() - cellSize * 0.25,
                                    numberMetrics.height()),
                             Qt::AlignRight | Qt::AlignVCenter,
                             label);
        }

        if (cellSize >= 5.0) {
            for (int row = 0; row < snapshot.height; ++row) {
                for (int column = 0; column < snapshot.width; ++column) {
                    const QColor cellColor = snapshot.cells[row * snapshot.width + column];
                    if (!cellColor.isValid()) {
                        continue;
                    }

                    const LegendEntry entry = legendLookup.value(normalizedHex(cellColor));
                    if (entry.symbol.isEmpty()) {
                        continue;
                    }

                    int symbolPixels = qMax(4, static_cast<int>(std::floor(cellSize * 0.66)));
                    if (entry.symbol.size() > 1) {
                        symbolPixels = qMax(3, static_cast<int>(std::floor(cellSize * 0.50)));
                    }

                    QFont symbolFont = panelBodyFont;
                    symbolFont.setPixelSize(qMin(symbolPixels, 96));
                    symbolFont.setBold(true);
                    painter.setFont(symbolFont);
                    painter.setPen(chartTextColor(cellColor));

                    const qreal pad = qMax<qreal>(1.0, cellSize / 8.0);
                    const QRectF cellRect(
                        chartRect.left() + column * cellSize,
                        chartRect.top() + row * cellSize,
                        cellSize,
                        cellSize
                    );
                    painter.drawText(cellRect.adjusted(pad, pad, -pad, -pad), Qt::AlignCenter, entry.symbol);
                }
            }
        }

        drawFooter(painter,
                   pageRect,
                   appVersion,
                   pageNumber,
                   QStringLiteral("Chart: %1 x %2 stitches | %3 stitched | %4 colors")
                       .arg(snapshot.width)
                       .arg(snapshot.height)
                       .arg(stitchedCount)
                       .arg(legendEntries.size()));
    };

    auto drawLegendPage = [&](int startIndex, int pageNumber) -> int {
        painter.fillRect(pageRect, Qt::white);

        QFont legendTitleFont = titleFont;
        legendTitleFont.setPointSize(16);
        painter.setFont(legendTitleFont);
        painter.setPen(QColor("#111827"));

        const QFontMetricsF legendTitleMetrics(legendTitleFont);
        qreal y = pageRect.top();
        painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), legendTitleMetrics.height() * 1.35),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         title + QStringLiteral(" - Legend"));
        y += legendTitleMetrics.height() * 1.45;

        painter.setFont(subtitleFont);
        painter.setPen(QColor("#4b5563"));
        painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), subtitleMetrics.height() * 1.35),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Symbol key and stitch counts. Blank chart squares are unstitched."));
        y += subtitleMetrics.height() * 2.0;

        if (legendEntries.isEmpty()) {
            painter.setFont(panelBodyFont);
            painter.setPen(QColor("#111827"));
            painter.drawText(QRectF(pageRect.left(), y, pageRect.width(), panelBodyMetrics.height() * 2.0),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("No stitched colors were found."));
            drawFooter(painter, pageRect, appVersion, pageNumber, QStringLiteral("Legend"));
            return startIndex;
        }

        const qreal columnGap = panelBodyMetrics.height() * 1.0;
        const int columnCount = pageRect.width() >= pageRect.height() ? 3 : 2;
        const qreal columnWidth = (pageRect.width() - columnGap * (columnCount - 1)) / columnCount;
        const qreal headerHeight = panelBodyMetrics.height() * 1.35;
        const qreal rowHeight = panelBodyMetrics.height() * 1.8;
        const qreal footerReserve = panelBodyMetrics.height() * 2.4;
        const int rowsPerColumn = qMax(1, static_cast<int>(std::floor((pageRect.bottom() - y - headerHeight - footerReserve) / rowHeight)));
        const int entriesPerPage = rowsPerColumn * columnCount;

        QFont headerFont = panelBodyFont;
        headerFont.setBold(true);
        QFont rowFont = panelBodyFont;
        QFont swatchSymbolFont = panelBodyFont;
        swatchSymbolFont.setBold(true);

        for (int column = 0; column < columnCount; ++column) {
            const qreal columnX = pageRect.left() + column * (columnWidth + columnGap);
            const QRectF headerRect(columnX, y, columnWidth, headerHeight);
            painter.fillRect(headerRect, QColor("#ebebeb"));
            painter.setPen(QColor("#b9b9b9"));
            painter.drawRect(headerRect);

            const qreal pad = panelBodyMetrics.height() * 0.35;
            const qreal swatchWidth = rowHeight * 1.05;
            const qreal stitchWidth = columnWidth * 0.18;
            const qreal codeWidth = columnWidth * 0.20;
            const qreal nameWidth = columnWidth - swatchWidth - stitchWidth - codeWidth - pad * 5.0;

            painter.setFont(headerFont);
            painter.setPen(QColor("#111827"));
            painter.drawText(QRectF(columnX + pad, y, swatchWidth, headerHeight), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Chart"));
            painter.drawText(QRectF(columnX + swatchWidth + pad * 2.0, y, codeWidth, headerHeight), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("DMC"));
            painter.drawText(QRectF(columnX + swatchWidth + codeWidth + pad * 3.0, y, nameWidth, headerHeight), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Name"));
            painter.drawText(QRectF(columnX + columnWidth - stitchWidth - pad, y, stitchWidth, headerHeight), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("Stitches"));
        }

        const qreal tableTop = y + headerHeight;
        int nextIndex = startIndex;
        const QFontMetricsF rowMetrics(rowFont);

        for (int localIndex = 0; localIndex < entriesPerPage && nextIndex < legendEntries.size(); ++localIndex, ++nextIndex) {
            const int column = localIndex / rowsPerColumn;
            const int row = localIndex % rowsPerColumn;
            const qreal columnX = pageRect.left() + column * (columnWidth + columnGap);
            const qreal rowY = tableTop + row * rowHeight;
            const QRectF rowRect(columnX, rowY, columnWidth, rowHeight);

            painter.fillRect(rowRect, row % 2 == 0 ? QColor("#ffffff") : QColor("#fafafa"));
            painter.setPen(QColor("#d0d0d0"));
            painter.drawRect(rowRect);

            const LegendEntry &entry = legendEntries[nextIndex];
            const qreal pad = panelBodyMetrics.height() * 0.35;
            const qreal swatchWidth = rowHeight * 1.05;
            const qreal stitchWidth = columnWidth * 0.18;
            const qreal codeWidth = columnWidth * 0.20;
            const qreal nameWidth = columnWidth - swatchWidth - stitchWidth - codeWidth - pad * 5.0;
            const qreal swatchSize = rowHeight * 0.62;
            const QRectF swatchRect(
                columnX + pad,
                rowY + (rowHeight - swatchSize) / 2.0,
                swatchSize,
                swatchSize
            );

            painter.fillRect(swatchRect, entry.color);
            painter.setPen(QColor("#374151"));
            painter.drawRect(swatchRect);

            swatchSymbolFont.setPixelSize(qBound(8, static_cast<int>(swatchSize * 0.58), 34));
            painter.setFont(swatchSymbolFont);
            painter.setPen(chartTextColor(entry.color));
            painter.drawText(swatchRect.adjusted(1, 1, -1, -1), Qt::AlignCenter, entry.symbol);

            painter.setFont(rowFont);
            painter.setPen(QColor("#111827"));
            painter.drawText(QRectF(columnX + swatchWidth + pad * 2.0, rowY, codeWidth, rowHeight),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             entry.code);
            painter.drawText(QRectF(columnX + swatchWidth + codeWidth + pad * 3.0, rowY, nameWidth, rowHeight),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             rowMetrics.elidedText(entry.name, Qt::ElideRight, static_cast<int>(nameWidth)));
            painter.drawText(QRectF(columnX + columnWidth - stitchWidth - pad, rowY, stitchWidth, rowHeight),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(entry.stitches));
        }

        drawFooter(painter,
                   pageRect,
                   appVersion,
                   pageNumber,
                   QStringLiteral("Legend entries %1-%2 of %3")
                       .arg(startIndex + 1)
                       .arg(nextIndex)
                       .arg(legendEntries.size()));
        return nextIndex;
    };

    int pageNumber = 1;
    drawChartPage(pageNumber);

    if (legendEntries.isEmpty()) {
        printer.newPage();
        ++pageNumber;
        drawLegendPage(0, pageNumber);
    } else {
        int legendIndex = 0;
        while (legendIndex < legendEntries.size()) {
            printer.newPage();
            ++pageNumber;
            legendIndex = drawLegendPage(legendIndex, pageNumber);
        }
    }

    painter.end();
    return true;
}
