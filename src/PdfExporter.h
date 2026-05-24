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

enum class PdfExportMode {
    Printable,
    PatternKeeper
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
        PdfExportMode mode = PdfExportMode::Printable,
        QString *errorMessage = nullptr
    );
};
