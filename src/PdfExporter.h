#pragma once

#include <QString>
#include <QVector>

#include "StitchCanvas.h"

struct PdfPaletteEntry {
    QString code;
    QString name;
    QString hex;
    QString symbol;
};

class PdfExporter
{
public:
    static bool exportPattern(
        const QString &filePath,
        const QString &title,
        const QString &appVersion,
        const StitchCanvas::PatternSnapshot &snapshot,
        const QVector<PdfPaletteEntry> &palette,
        QString *errorMessage = nullptr
    );
};
