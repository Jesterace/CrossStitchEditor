#pragma once

#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QPoint>
#include <QString>
#include <QVector>

#include "ImportImageDialog.h"
#include "PdfExporter.h"
#include "StitchCanvas.h"

class QAction;
class QCloseEvent;
class QGridLayout;
class QLabel;
class QPushButton;
class QTableWidget;
class QToolButton;
class QWidget;

struct ProjectPaletteEntry {
    QString code;
    QString name;
    QString hex;
    QString symbol;
};

struct CopiedCellBlock {
    int width = 0;
    int height = 0;
    QVector<QColor> cells;
    QVector<ProjectPaletteEntry> paletteEntries;

    bool isValid() const
    {
        return width > 0 && height > 0 && cells.size() == width * height;
    }
};

struct ProjectSnapshot {
    StitchCanvas::PatternSnapshot pattern;
    QVector<ProjectPaletteEntry> palette;
    int selectedPaletteIndex = 0;

    bool isValid() const
    {
        return pattern.isValid() && !palette.isEmpty();
    }
};

struct ImportConversionResult {
    bool isValid = false;
    QString errorText;
    int width = 0;
    int height = 0;
    QVector<QColor> cells;
    QVector<ProjectPaletteEntry> paletteEntries;
    bool replacesPalette = false;
    int colorCount = 0;
    int emptyCount = 0;
    QImage previewImage;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void setupUi();
    void setupMenus();
    void selectPaletteEntry(int index);
    void selectTool(StitchCanvas::Tool tool, const QString &name);
    void openAddColorDialog();
    void addOrSelectColor(const QString &code, const QString &name, const QString &hex);
    void removeSelectedColor();
    void resetProjectPalette();
    void rebuildPaletteSwatches();
    void rebuildLegend();
    void refreshProjectPaletteUi();
    void updatePaletteSelection();
    void updateCanvasColorSymbols();
    void updateSelectionStatus();
    void updateEditActions();
    void updateWindowTitle();
    void setProjectDirty(bool dirty);
    bool maybeSaveUnsavedChanges();
    int findPaletteEntryByCode(const QString &code) const;
    QString nextAvailableSymbol() const;
    QJsonArray paletteToJson() const;
    QVector<ProjectPaletteEntry> paletteFromJson(const QJsonObject &object) const;

    void newPattern();
    void importImage();
    void exportPrintablePdf();
    void exportPatternKeeperPdf();
    void exportPdf(PdfExportMode mode);
    void openPattern();
    void savePattern();
    void savePatternAs();
    void undo();
    void redo();
    void selectAll();
    void clearSelection();
    void cropToSelection();
    void copySelection();
    void cutSelection();
    void pasteClipboard();
    void pasteImageFromClipboard();
    void commitFloatingPaste();
    void cancelFloatingPaste();
    void deleteSelection();
    void zoomIn();
    void zoomOut();
    void resetZoom();
    void updateZoomUi();

    bool saveCurrentProject();
    bool saveProjectAs();
    bool writePatternFile(const QString &filePath);
    bool readPatternFile(const QString &filePath);
    bool ensureNoFloatingPasteForSave();
    QPoint pasteTargetCell() const;
    void startFloatingPaste(
        const StitchCanvas::CellBlock &block,
        const QPoint &topLeft,
        const QVector<ProjectPaletteEntry> &paletteEntries
    );
    ImportConversionResult convertImportedImage(const QImage &image, const ImportImageSettings &settings) const;
    QVector<ProjectPaletteEntry> dmcPaletteFromImage(const QImage &scaledImage, int maxColors) const;
    QColor nearestPaletteColor(const QColor &color) const;
    QColor nearestPaletteColor(const QColor &color, const QVector<ProjectPaletteEntry> &palette) const;
    bool copySelectionToClipboard();
    QImage clipboardImage() const;
    bool addMissingPaletteEntries(
        const QVector<ProjectPaletteEntry> &entries,
        bool *changed,
        QString *errorMessage
    );
    void pushUndoSnapshot();
    void popUndoSnapshot();
    void clearUndoHistory();
    void updateHistoryActions();
    void handleCanvasCellsChanged();
    ProjectSnapshot projectSnapshot() const;
    void restoreProjectSnapshot(const ProjectSnapshot &snapshot);
    int findPaletteEntryByHex(const QString &hex) const;
    bool symbolIsInUse(const QString &symbol) const;
    QString uniquePasteCode(const QString &preferredCode, const QString &hex) const;

    StitchCanvas *m_canvas = nullptr;
    QWidget *m_swatchContainer = nullptr;
    QGridLayout *m_swatchGrid = nullptr;
    QTableWidget *m_legendTable = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_cutAction = nullptr;
    QAction *m_pasteAction = nullptr;
    QAction *m_clearSelectionAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_zoomInAction = nullptr;
    QAction *m_zoomOutAction = nullptr;
    QAction *m_resetZoomAction = nullptr;
    QToolButton *m_moveToolButton = nullptr;
    QVector<QPushButton *> m_colorSwatches;
    QVector<ProjectPaletteEntry> m_projectPalette;
    QVector<ProjectPaletteEntry> m_floatingPastePaletteEntries;
    CopiedCellBlock m_clipboard;
    QVector<ProjectSnapshot> m_undoStack;
    QVector<ProjectSnapshot> m_redoStack;
    QLabel *m_selectedPreview = nullptr;
    QLabel *m_selectedCodeValue = nullptr;
    QLabel *m_selectedNameValue = nullptr;
    QLabel *m_selectedSymbolValue = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QPushButton *m_addColorButton = nullptr;
    QPushButton *m_removeColorButton = nullptr;
    QString m_currentFilePath;
    QString m_selectedColorText;
    QString m_selectedToolName = "Pencil";
    int m_selectedPaletteIndex = 0;
    bool m_isDirty = false;
    bool m_isLoadingProject = false;
};
