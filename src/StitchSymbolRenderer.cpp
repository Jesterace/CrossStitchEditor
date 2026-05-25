#include "StitchSymbolRenderer.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>

namespace StitchSymbols {
namespace {
constexpr const char *GlyphTokenPrefix = "glyph:";

int positiveModulo(int value, int divisor)
{
    if (divisor <= 0) {
        return 0;
    }

    const int remainder = value % divisor;
    return remainder < 0 ? remainder + divisor : remainder;
}

int glyphTokenIndex(const QString &symbol)
{
    const QString lower = symbol.trimmed().toLower();
    if (!lower.startsWith(QLatin1String(GlyphTokenPrefix))) {
        return -1;
    }

    bool ok = false;
    const int index = lower.mid(QString::fromLatin1(GlyphTokenPrefix).size()).toInt(&ok);
    return ok && index >= 0 ? index : -1;
}

QVector<QString> legacySymbolPool()
{
    QVector<QString> symbols;
    symbols.reserve(66);
    symbols << QString(QChar(0x25CF)) << QString(QChar(0x25A0)) << QString(QChar(0x25B2))
            << QString(QChar(0x2605)) << QString(QChar(0x2663)) << QString(QChar(0x25C6))
            << QString(QChar(0x25CB)) << QString(QChar(0x271A)) << QString(QChar(0x2716))
            << QString(QChar(0x25C7)) << QString(QChar(0x25BC)) << QString(QChar(0x2600))
            << QString(QChar(0x266B)) << QString(QChar(0x2660)) << QString(QChar(0x2665))
            << QString(QChar(0x273F)) << QString(QChar(0x2726)) << QString(QChar(0x2727));

    for (QChar letter = QLatin1Char('A'); letter <= QLatin1Char('Z'); letter = QChar(letter.unicode() + 1)) {
        symbols.append(QString(letter));
    }
    for (QChar digit = QLatin1Char('0'); digit <= QLatin1Char('9'); digit = QChar(digit.unicode() + 1)) {
        symbols.append(QString(digit));
    }

    symbols << QStringLiteral("+") << QStringLiteral("-") << QStringLiteral("/")
            << QStringLiteral("\\") << QStringLiteral("=") << QStringLiteral("?")
            << QStringLiteral("!") << QStringLiteral("@") << QStringLiteral("#")
            << QStringLiteral("%");
    return symbols;
}

QString jesterSymbolFontFamily()
{
    static const QString family = [] {
        const int fontId = QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fonts/JesterStitchSymbols.ttf"));
        const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
        return families.isEmpty() ? QString() : families.first();
    }();

    return family;
}

QFont symbolFontForRect(const QPainter &painter, const QRectF &rect)
{
    const qreal side = qMin(rect.width(), rect.height());

    QFont font = painter.font();
    const QString symbolFamily = jesterSymbolFontFamily();
    if (!symbolFamily.isEmpty()) {
        font.setFamily(symbolFamily);
    }

    font.setBold(false);
    font.setPixelSize(qBound(8, static_cast<int>(side * 0.92), 128));
    return font;
}

void drawCenteredText(QPainter &painter, const QString &symbol, const QRectF &rect)
{
    const QFontMetricsF metrics(painter.font());
    const QRectF bounds = metrics.boundingRect(symbol);
    const QPointF topLeft(
        rect.center().x() - bounds.width() / 2.0 - bounds.left(),
        rect.center().y() - bounds.height() / 2.0 - bounds.top()
    );
    painter.drawText(topLeft, symbol);
}
}

const QVector<QString> &symbolPool()
{
    static const QVector<QString> symbols = [] {
        QVector<QString> generated;
        generated.reserve(64);
        for (int index = 0; index < 64; ++index) {
            generated.append(QString(QChar(0xE000 + index)));
        }
        return generated;
    }();

    return symbols;
}

QString symbolForIndex(int symbolIndex)
{
    const QVector<QString> &symbols = symbolPool();
    if (symbols.isEmpty()) {
        return QString();
    }

    return symbols[positiveModulo(symbolIndex, symbols.size())];
}

QString normalizedSymbol(const QString &symbol, int fallbackIndex)
{
    const QString trimmed = symbol.trimmed();
    if (trimmed.isEmpty()) {
        return symbolForIndex(fallbackIndex);
    }

    const int glyphIndex = glyphTokenIndex(trimmed);
    if (glyphIndex >= 0) {
        return symbolForIndex(glyphIndex);
    }

    const int poolIndex = symbolPool().indexOf(trimmed);
    if (poolIndex >= 0) {
        return symbolPool()[poolIndex];
    }

    const QVector<QString> legacySymbols = legacySymbolPool();
    const int legacyIndex = legacySymbols.indexOf(trimmed);
    if (legacyIndex >= 0) {
        return symbolForIndex(legacyIndex);
    }

    return symbolForIndex(fallbackIndex);
}

QColor symbolInkColor(const QColor &fillColor)
{
    if (!fillColor.isValid()) {
        return QColor(Qt::black);
    }

    const int brightness = (fillColor.red() * 299 + fillColor.green() * 587 + fillColor.blue() * 114) / 1000;
    return brightness > 130 ? QColor("#111827") : QColor(Qt::white);
}

void drawStitchSymbol(QPainter &painter, const QString &symbol, const QRectF &rect, const QColor &inkColor)
{
    if (symbol.isEmpty() || !rect.isValid() || rect.isEmpty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setFont(symbolFontForRect(painter, rect));
    painter.setPen(inkColor);
    painter.setBrush(Qt::NoBrush);
    drawCenteredText(painter, symbol, rect);
    painter.restore();
}

QPixmap symbolPixmap(
    const QString &symbol,
    const QSize &size,
    const QColor &backgroundColor,
    const QColor &inkColor,
    const QColor &borderColor
)
{
    if (!size.isValid() || size.isEmpty()) {
        return QPixmap();
    }

    QPixmap pixmap(size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF rect(0.0, 0.0, size.width(), size.height());
    if (backgroundColor.isValid()) {
        painter.fillRect(rect, backgroundColor);
    }

    if (borderColor.isValid()) {
        painter.setPen(QPen(borderColor, 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect.adjusted(0.5, 0.5, -0.5, -0.5));
    }

    drawStitchSymbol(painter, symbol, rect.adjusted(2.0, 2.0, -2.0, -2.0), inkColor);
    return pixmap;
}

}
