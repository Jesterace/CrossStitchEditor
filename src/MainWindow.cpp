#include "AddColorDialog.h"
#include "DmcColorDatabase.h"
#include "ImportImageDialog.h"
#include "MainWindow.h"
#include "PdfExporter.h"
#include "StitchCanvas.h"
#include "StitchSymbolRenderer.h"

#include <algorithm>
#include <limits>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QColor>
#include <QCloseEvent>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QKeySequence>
#include <QLabel>
#include <QLayoutItem>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QPixmap>
#include <QScrollArea>
#include <QSet>
#include <QSize>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>

namespace {
constexpr int DefaultPatternSize = 32;
constexpr int MaxPatternSize = 300;
constexpr int SwatchColumns = 5;
constexpr int UndoHistoryLimit = 50;
constexpr int MinZoomPercent = 25;
constexpr int MaxZoomPercent = 400;
constexpr int DefaultZoomPercent = 100;
constexpr const char *AppVersion = "0.25";
constexpr const char *AppTitle = "CrossStitchEditor v0.25";
constexpr const char *ProjectPaletteKey = "palette";

struct ColorSymbolAlias {
    const char *hex;
    const char *symbol;
};

struct ColorBucket {
    int key = 0;
    int count = 0;
    qint64 redSum = 0;
    qint64 greenSum = 0;
    qint64 blueSum = 0;
};

constexpr ColorSymbolAlias LegacyColorSymbolAliases[] = {
    {"#3b82f6", "●"},
    {"#ef4444", "■"},
    {"#22c55e", "▲"},
    {"#eab308", "★"},
    {"#a855f7", "♣"},
    {"#111827", "◆"}
};

const QVector<QString> &symbolPool()
{
    return StitchSymbols::symbolPool();
}

QVector<ProjectPaletteEntry> starterProjectPalette()
{
    static const QVector<const char *> starterCodes = {
        "310", "B5200", "666", "321", "742",
        "973", "700", "699", "995", "797",
        "550", "3837", "898", "415", "3799"
    };

    const QVector<DmcColor> &dmcColors = DmcColorDatabase::colors();
    const QVector<QString> &symbols = symbolPool();
    QVector<ProjectPaletteEntry> palette;
    palette.reserve(qMin(starterCodes.size(), symbols.size()));

    for (const char *starterCode : starterCodes) {
        if (palette.size() >= symbols.size()) {
            break;
        }

        const QString targetCode = QString::fromLatin1(starterCode);
        for (const DmcColor &dmcColor : dmcColors) {
            if (dmcColor.code.compare(targetCode, Qt::CaseInsensitive) != 0) {
                continue;
            }

            palette.append({
                dmcColor.code,
                dmcColor.name,
                dmcColor.hex,
                symbols[palette.size()]
            });
            break;
        }
    }

    if (palette.isEmpty()) {
        for (const DmcColor &dmcColor : dmcColors) {
            if (palette.size() >= starterCodes.size() || palette.size() >= symbols.size()) {
                break;
            }

            palette.append({dmcColor.code, dmcColor.name, dmcColor.hex, symbols[palette.size()]});
        }
    }

    return palette;
}

QString nextAvailableSymbolFrom(const QSet<QString> &usedSymbols)
{
    const QVector<QString> &symbols = symbolPool();
    for (const QString &symbol : symbols) {
        if (!usedSymbols.contains(symbol)) {
            return symbol;
        }
    }

    if (symbols.isEmpty()) {
        return QString();
    }

    return symbols[usedSymbols.size() % symbols.size()];
}

QString normalizedCode(const QString &code)
{
    return code.trimmed().toCaseFolded();
}

QString normalizedHex(const QString &hex)
{
    const QColor color(hex.trimmed());
    if (!color.isValid()) {
        return QString();
    }

    return color.name(QColor::HexRgb).toUpper();
}

QString chartTextColor(const QColor &color)
{
    const int brightness = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    return brightness > 130 ? "#111827" : "#ffffff";
}

int rgbDistanceSquared(const QColor &left, const QColor &right)
{
    const int redDelta = left.red() - right.red();
    const int greenDelta = left.green() - right.green();
    const int blueDelta = left.blue() - right.blue();
    return redDelta * redDelta + greenDelta * greenDelta + blueDelta * blueDelta;
}

int quantizedRgbKey(const QColor &color)
{
    return ((color.red() >> 4) << 8)
        | ((color.green() >> 4) << 4)
        | (color.blue() >> 4);
}

QVector<ColorBucket> sortedColorBucketsFromImage(const QImage &image)
{
    QHash<int, ColorBucket> buckets;

    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() == 0) {
                continue;
            }

            const int key = quantizedRgbKey(color);
            ColorBucket &bucket = buckets[key];
            bucket.key = key;
            ++bucket.count;
            bucket.redSum += color.red();
            bucket.greenSum += color.green();
            bucket.blueSum += color.blue();
        }
    }

    QVector<ColorBucket> sortedBuckets;
    sortedBuckets.reserve(buckets.size());
    for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
        sortedBuckets.append(it.value());
    }

    std::sort(sortedBuckets.begin(), sortedBuckets.end(), [](const ColorBucket &left, const ColorBucket &right) {
        if (left.count != right.count) {
            return left.count > right.count;
        }

        return left.key < right.key;
    });

    return sortedBuckets;
}

QColor representativeColorForBucket(const ColorBucket &bucket)
{
    return QColor(
        qRound(static_cast<double>(bucket.redSum) / static_cast<double>(bucket.count)),
        qRound(static_cast<double>(bucket.greenSum) / static_cast<double>(bucket.count)),
        qRound(static_cast<double>(bucket.blueSum) / static_cast<double>(bucket.count))
    );
}

QString importModeText(ImportPaletteMode mode)
{
    switch (mode) {
    case ImportPaletteMode::UseCurrentPalette:
        return "Use current project palette";
    case ImportPaletteMode::MatchToDmcColors:
        return "Match to DMC colors";
    }

    return "Unknown";
}

QString dmcColorText(const ProjectPaletteEntry &entry)
{
    return QString("DMC %1 %2").arg(entry.code, entry.name);
}

QString dmcCodeText(const ProjectPaletteEntry &entry)
{
    return QString("DMC %1").arg(entry.code);
}

QString paletteSwatchStyle(const ProjectPaletteEntry &entry, bool selected)
{
    const QColor color(entry.hex);
    const int borderWidth = selected ? 3 : 1;
    const QString borderColor = selected ? "#2563eb" : "#6b7280";

    return QString(
        "QPushButton {"
        " background-color: %1;"
        " color: %2;"
        " border: %3px solid %4;"
        " border-radius: 4px;"
        " padding: 0px;"
        " font-size: 17px;"
        " font-weight: 700;"
        "}"
        "QPushButton:hover { border-color: #1d4ed8; }"
    ).arg(entry.hex, chartTextColor(color), QString::number(borderWidth), borderColor);
}

QString addColorSwatchStyle()
{
    return QString(
        "QPushButton {"
        " background-color: #ffffff;"
        " color: #111827;"
        " border: 1px dashed #6b7280;"
        " border-radius: 4px;"
        " padding: 0px;"
        " font-size: 20px;"
        " font-weight: 700;"
        "}"
        "QPushButton:hover { border-color: #2563eb; background-color: #eff6ff; }"
    );
}

QString symbolForEntry(const ProjectPaletteEntry &entry, int fallbackIndex)
{
    return StitchSymbols::normalizedSymbol(entry.symbol, fallbackIndex);
}

QString normalizedSymbolToken(const QString &symbol, int fallbackIndex)
{
    return StitchSymbols::normalizedSymbol(symbol, fallbackIndex);
}

QColor symbolInkForEntry(const ProjectPaletteEntry &entry)
{
    return StitchSymbols::symbolInkColor(QColor(entry.hex));
}

QPixmap symbolPreviewPixmap(const ProjectPaletteEntry &entry, int fallbackIndex, const QSize &size, const QColor &borderColor)
{
    const QColor background(entry.hex);
    return StitchSymbols::symbolPixmap(
        symbolForEntry(entry, fallbackIndex),
        size,
        background,
        StitchSymbols::symbolInkColor(background),
        borderColor
    );
}

QIcon transparentSymbolIcon(const ProjectPaletteEntry &entry, int fallbackIndex, const QSize &size)
{
    return QIcon(StitchSymbols::symbolPixmap(
        symbolForEntry(entry, fallbackIndex),
        size,
        QColor(Qt::transparent),
        symbolInkForEntry(entry)
    ));
}

void addColorSymbol(QHash<QString, QString> &colorSymbols, const QString &hex, const QString &symbol, int fallbackIndex)
{
    const QColor color(hex);
    if (!color.isValid()) {
        return;
    }

    colorSymbols.insert(color.name(QColor::HexRgb).toLower(), normalizedSymbolToken(symbol, fallbackIndex));
}

bool cellBlockHasStitches(const QVector<QColor> &cells)
{
    for (const QColor &color : cells) {
        if (color.isValid()) {
            return true;
        }
    }

    return false;
}

QVector<ProjectPaletteEntry> paletteEntriesUsedByCells(
    const QVector<ProjectPaletteEntry> &entries,
    const QVector<QColor> &cells
)
{
    QSet<QString> usedHexes;
    for (const QColor &cellColor : cells) {
        if (cellColor.isValid()) {
            usedHexes.insert(normalizedHex(cellColor.name(QColor::HexRgb)));
        }
    }

    QVector<ProjectPaletteEntry> usedEntries;
    usedEntries.reserve(qMin(entries.size(), static_cast<int>(usedHexes.size())));
    for (const ProjectPaletteEntry &entry : entries) {
        if (usedHexes.contains(normalizedHex(entry.hex))) {
            usedEntries.append(entry);
        }
    }

    return usedEntries;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupUi();
}

void MainWindow::setupUi()
{
    updateWindowTitle();
    resize(1180, 760);
    resetProjectPalette();

    setupMenus();

    auto *central = new QWidget(this);
    auto *layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_canvas = new StitchCanvas(central);
    updateCanvasColorSymbols();
    connect(m_canvas, &StitchCanvas::editAboutToChange, this, &MainWindow::pushUndoSnapshot);
    connect(m_canvas, &StitchCanvas::cellsChanged, this, &MainWindow::handleCanvasCellsChanged);
    connect(m_canvas, &StitchCanvas::selectionChanged, this, [this]() {
        updateSelectionStatus();
        updateEditActions();
    });
    connect(m_canvas, &StitchCanvas::zoomChanged, this, &MainWindow::updateZoomUi);
    connect(m_canvas, &StitchCanvas::floatingPasteCommitRequested, this, &MainWindow::commitFloatingPaste);
    connect(m_canvas, &StitchCanvas::floatingPasteCancelRequested, this, &MainWindow::cancelFloatingPaste);
    connect(m_canvas, &StitchCanvas::floatingSelectionMoveStarted, this, [this]() {
        m_floatingPastePaletteEntries.clear();
        updateEditActions();
        statusBar()->showMessage("Moving selection: drag or arrow keys to move, Enter to place, Esc to cancel");
    });

    if (QClipboard *clipboard = QApplication::clipboard()) {
        connect(clipboard, &QClipboard::dataChanged, this, &MainWindow::updateEditActions);
    }

    auto *zoomToolBar = addToolBar("Zoom");
    zoomToolBar->setMovable(false);
    zoomToolBar->setFloatable(false);
    zoomToolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    zoomToolBar->addAction(m_zoomOutAction);

    m_zoomLabel = new QLabel(zoomToolBar);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    m_zoomLabel->setMinimumWidth(52);
    m_zoomLabel->setToolTip("Current zoom");
    m_zoomLabel->setStyleSheet("QLabel { padding: 2px 8px; color: #111827; }");
    zoomToolBar->addWidget(m_zoomLabel);

    zoomToolBar->addAction(m_zoomInAction);
    zoomToolBar->addAction(m_resetZoomAction);

    auto *toolPanel = new QWidget(central);
    toolPanel->setObjectName("ToolPanel");
    toolPanel->setFixedWidth(72);
    toolPanel->setStyleSheet(
        "QWidget#ToolPanel { background: #f8fafc; border-right: 1px solid #d1d5db; }"
        "QLabel { color: #374151; font-weight: 700; }"
        "QToolButton {"
        " background: #ffffff;"
        " border: 2px solid #cbd5e1;"
        " border-radius: 5px;"
        " color: #111827;"
        " padding: 0px;"
        "}"
        "QToolButton:checked {"
        " background: #eff6ff;"
        " border: 3px solid #2563eb;"
        " color: #111827;"
        " font-weight: 700;"
        "}"
        "QToolButton:hover { border-color: #2563eb; }"
    );

    auto *toolLayout = new QVBoxLayout(toolPanel);
    toolLayout->setContentsMargins(10, 12, 10, 12);
    toolLayout->setSpacing(8);

    auto *toolTitle = new QLabel("Tools", toolPanel);
    toolTitle->setAlignment(Qt::AlignCenter);
    toolLayout->addWidget(toolTitle);

    auto *toolGroup = new QButtonGroup(toolPanel);
    toolGroup->setExclusive(true);

    struct ToolAction {
        const char *name;
        const char *iconPath;
        StitchCanvas::Tool tool;
    };

    const ToolAction tools[] = {
        {"Pencil", ":/resources/icons/pencil.svg", StitchCanvas::Tool::Pencil},
        {"Eraser", ":/resources/icons/eraser.svg", StitchCanvas::Tool::Eraser},
        {"Fill", ":/resources/icons/fill.svg", StitchCanvas::Tool::Fill},
        {"Select", ":/resources/icons/select.svg", StitchCanvas::Tool::Select},
        {"Move", ":/resources/icons/move.svg", StitchCanvas::Tool::Move}
    };

    for (const auto &entry : tools) {
        auto *button = new QToolButton(toolPanel);
        button->setIcon(QIcon(entry.iconPath));
        button->setIconSize(QSize(28, 28));
        button->setCheckable(true);
        button->setToolTip(entry.name);
        button->setAccessibleName(entry.name);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setFixedSize(46, 46);
        toolGroup->addButton(button);

        if (entry.tool == StitchCanvas::Tool::Pencil) {
            button->setChecked(true);
        }
        if (entry.tool == StitchCanvas::Tool::Move) {
            m_moveToolButton = button;
        }

        connect(button, &QToolButton::clicked, this, [this, entry]() {
            selectTool(entry.tool, QString::fromLatin1(entry.name));
        });

        toolLayout->addWidget(button, 0, Qt::AlignHCenter);
    }

    toolLayout->addStretch();

    auto *scrollArea = new QScrollArea(central);
    scrollArea->setWidget(m_canvas);
    scrollArea->setWidgetResizable(false);
    scrollArea->setAlignment(Qt::AlignCenter);

    auto *rightPanel = new QWidget(central);
    rightPanel->setObjectName("RightPanel");
    rightPanel->setMinimumWidth(300);
    rightPanel->setMaximumWidth(360);
    rightPanel->setStyleSheet(
        "QWidget#RightPanel { background: #f8fafc; border-left: 1px solid #d1d5db; }"
        "QGroupBox {"
        " border: 1px solid #d1d5db;"
        " border-radius: 6px;"
        " margin-top: 12px;"
        " background: #ffffff;"
        "}"
        "QGroupBox::title { color: #111827; font-weight: 700; subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
    );

    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(12, 10, 12, 12);
    rightLayout->setSpacing(10);

    auto *projectColorsGroup = new QGroupBox("Project Colors", rightPanel);
    auto *projectColorsLayout = new QVBoxLayout(projectColorsGroup);
    projectColorsLayout->setContentsMargins(10, 12, 10, 10);
    projectColorsLayout->setSpacing(6);

    auto *swatchScrollArea = new QScrollArea(projectColorsGroup);
    swatchScrollArea->setFrameShape(QFrame::NoFrame);
    swatchScrollArea->setWidgetResizable(true);
    swatchScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    swatchScrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    swatchScrollArea->setMinimumHeight(82);
    swatchScrollArea->setMaximumHeight(138);

    auto *swatchContainer = new QWidget(swatchScrollArea);
    auto *swatchGrid = new QGridLayout(swatchContainer);
    swatchGrid->setContentsMargins(0, 0, 0, 0);
    swatchGrid->setSpacing(6);
    m_swatchContainer = swatchContainer;
    m_swatchGrid = swatchGrid;

    swatchScrollArea->setWidget(swatchContainer);
    rebuildPaletteSwatches();
    projectColorsLayout->addWidget(swatchScrollArea);
    rightLayout->addWidget(projectColorsGroup);

    auto *selectedColorGroup = new QGroupBox("Selected Color", rightPanel);
    auto *selectedColorLayout = new QGridLayout(selectedColorGroup);
    selectedColorLayout->setContentsMargins(10, 12, 10, 10);
    selectedColorLayout->setHorizontalSpacing(8);
    selectedColorLayout->setVerticalSpacing(6);

    m_selectedPreview = new QLabel(selectedColorGroup);
    m_selectedPreview->setFixedSize(38, 38);
    m_selectedPreview->setAlignment(Qt::AlignCenter);

    auto *codeLabel = new QLabel("Code", selectedColorGroup);
    auto *nameLabel = new QLabel("Name", selectedColorGroup);
    auto *symbolLabel = new QLabel("Symbol", selectedColorGroup);
    codeLabel->setStyleSheet("color: #4b5563;");
    nameLabel->setStyleSheet("color: #4b5563;");
    symbolLabel->setStyleSheet("color: #4b5563;");

    m_selectedCodeValue = new QLabel(selectedColorGroup);
    m_selectedNameValue = new QLabel(selectedColorGroup);
    m_selectedSymbolValue = new QLabel(selectedColorGroup);

    QFont selectedValueFont = m_selectedCodeValue->font();
    selectedValueFont.setBold(true);
    m_selectedCodeValue->setFont(selectedValueFont);
    m_selectedNameValue->setFont(selectedValueFont);
    m_selectedSymbolValue->setFont(selectedValueFont);

    selectedColorLayout->addWidget(m_selectedPreview, 0, 0, 3, 1, Qt::AlignTop);
    selectedColorLayout->addWidget(codeLabel, 0, 1);
    selectedColorLayout->addWidget(m_selectedCodeValue, 0, 2);
    selectedColorLayout->addWidget(nameLabel, 1, 1);
    selectedColorLayout->addWidget(m_selectedNameValue, 1, 2);
    selectedColorLayout->addWidget(symbolLabel, 2, 1);
    selectedColorLayout->addWidget(m_selectedSymbolValue, 2, 2);

    m_removeColorButton = new QPushButton("Remove Color", selectedColorGroup);
    m_removeColorButton->setFixedHeight(28);
    m_removeColorButton->setToolTip("Remove the selected project color");
    m_removeColorButton->setStyleSheet(
        "QPushButton {"
        " background-color: #ffffff;"
        " border: 1px solid #cbd5e1;"
        " border-radius: 4px;"
        " color: #111827;"
        " padding: 3px 8px;"
        "}"
        "QPushButton:hover { border-color: #dc2626; color: #991b1b; }"
    );
    connect(m_removeColorButton, &QPushButton::clicked, this, &MainWindow::removeSelectedColor);
    selectedColorLayout->addWidget(m_removeColorButton, 3, 0, 1, 3);

    selectedColorLayout->setColumnStretch(2, 1);
    rightLayout->addWidget(selectedColorGroup);

    auto *legendGroup = new QGroupBox("Legend", rightPanel);
    auto *legendLayout = new QVBoxLayout(legendGroup);
    legendLayout->setContentsMargins(10, 12, 10, 10);

    auto *legendTable = new QTableWidget(0, 4, legendGroup);
    legendTable->setHorizontalHeaderLabels({"Chart", "DMC", "Name", "Stitches"});
    legendTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    legendTable->setSelectionMode(QAbstractItemView::NoSelection);
    legendTable->setFocusPolicy(Qt::NoFocus);
    legendTable->setAlternatingRowColors(true);
    legendTable->setShowGrid(false);
    legendTable->verticalHeader()->hide();
    legendTable->horizontalHeader()->setStretchLastSection(false);
    legendTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    legendTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    legendTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    legendTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_legendTable = legendTable;
    rebuildLegend();

    legendLayout->addWidget(legendTable);
    rightLayout->addWidget(legendGroup, 1);

    layout->addWidget(toolPanel);
    layout->addWidget(scrollArea, 1);
    layout->addWidget(rightPanel);
    setCentralWidget(central);
    selectPaletteEntry(0);
    updateHistoryActions();
    updateZoomUi();
    updateWindowTitle();
    updateEditActions();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maybeSaveUnsavedChanges()) {
        event->accept();
        return;
    }

    event->ignore();
}

void MainWindow::selectPaletteEntry(int index)
{
    if (index < 0 || index >= m_projectPalette.size()) {
        return;
    }

    m_selectedPaletteIndex = index;
    const ProjectPaletteEntry &entry = m_projectPalette[m_selectedPaletteIndex];
    if (m_canvas != nullptr) {
        m_canvas->setCurrentColor(QColor(entry.hex));
    }
    m_selectedColorText = dmcColorText(entry);
    updatePaletteSelection();
    updateSelectionStatus();
}

void MainWindow::selectTool(StitchCanvas::Tool tool, const QString &name)
{
    if (m_canvas == nullptr) {
        return;
    }

    if (m_canvas->hasFloatingPaste() && tool != StitchCanvas::Tool::Move) {
        cancelFloatingPaste();
    }

    m_canvas->setCurrentTool(tool);
    m_selectedToolName = name;

    if (tool == StitchCanvas::Tool::Move && m_moveToolButton != nullptr) {
        m_moveToolButton->setChecked(true);
    }

    updateSelectionStatus();
}

void MainWindow::openAddColorDialog()
{
    AddColorDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const DmcColor color = dialog.selectedColor();
    addOrSelectColor(color.code, color.name, color.hex);
}

void MainWindow::addOrSelectColor(const QString &code, const QString &name, const QString &hex)
{
    const int existingIndex = findPaletteEntryByCode(code);
    if (existingIndex >= 0) {
        selectPaletteEntry(existingIndex);
        return;
    }

    const QString normalizedColorHex = normalizedHex(hex);
    if (code.trimmed().isEmpty() || name.trimmed().isEmpty() || normalizedColorHex.isEmpty()) {
        return;
    }

    const QString symbol = nextAvailableSymbol();
    if (symbol.isEmpty()) {
        QMessageBox::warning(this, "Add Color Failed", "No chart symbols are available for another project color.");
        return;
    }

    pushUndoSnapshot();
    m_projectPalette.append({code.trimmed(), name.trimmed(), normalizedColorHex, symbol});
    rebuildPaletteSwatches();
    rebuildLegend();
    updateCanvasColorSymbols();
    selectPaletteEntry(m_projectPalette.size() - 1);
    setProjectDirty(true);
}

void MainWindow::removeSelectedColor()
{
    if (m_projectPalette.size() <= 1) {
        QMessageBox::information(this, "Remove Color", "The project palette must contain at least one color.");
        return;
    }

    if (m_selectedPaletteIndex < 0 || m_selectedPaletteIndex >= m_projectPalette.size()) {
        return;
    }

    const int removeIndex = m_selectedPaletteIndex;
    const ProjectPaletteEntry entry = m_projectPalette[removeIndex];
    const QColor color(entry.hex);
    const int stitchCount = m_canvas == nullptr ? 0 : m_canvas->stitchCountForColor(color);

    if (stitchCount > 0) {
        const QMessageBox::StandardButton response = QMessageBox::warning(
            this,
            "Remove Color",
            QString("This color is used by %1 stitches. Remove it and erase those stitches?").arg(stitchCount),
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel
        );

        if (response != QMessageBox::Yes) {
            return;
        }
    }

    pushUndoSnapshot();
    if (stitchCount > 0) {
        m_canvas->clearColor(color);
    }

    m_projectPalette.removeAt(removeIndex);
    if (m_selectedPaletteIndex >= m_projectPalette.size()) {
        m_selectedPaletteIndex = m_projectPalette.size() - 1;
    }

    rebuildPaletteSwatches();
    rebuildLegend();
    updateCanvasColorSymbols();
    selectPaletteEntry(m_selectedPaletteIndex);
    setProjectDirty(true);
}

void MainWindow::resetProjectPalette()
{
    m_projectPalette = starterProjectPalette();
    m_selectedPaletteIndex = 0;
}

void MainWindow::rebuildPaletteSwatches()
{
    if (m_swatchGrid == nullptr || m_swatchContainer == nullptr) {
        return;
    }

    while (QLayoutItem *item = m_swatchGrid->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            delete widget;
        }
        delete item;
    }

    m_colorSwatches.clear();
    m_addColorButton = nullptr;

    for (int index = 0; index < m_projectPalette.size(); ++index) {
        const ProjectPaletteEntry &entry = m_projectPalette[index];
        auto *button = new QPushButton(m_swatchContainer);
        button->setFixedSize(34, 34);
        button->setIcon(transparentSymbolIcon(entry, index, QSize(28, 28)));
        button->setIconSize(QSize(28, 28));
        button->setToolTip(QString("%1 - %2").arg(dmcCodeText(entry), entry.name));
        button->setStyleSheet(paletteSwatchStyle(entry, index == m_selectedPaletteIndex));

        connect(button, &QPushButton::clicked, this, [this, index]() {
            selectPaletteEntry(index);
        });

        m_colorSwatches.append(button);
        m_swatchGrid->addWidget(button, index / SwatchColumns, index % SwatchColumns);
    }

    const int addIndex = m_projectPalette.size();
    m_addColorButton = new QPushButton("+", m_swatchContainer);
    m_addColorButton->setFixedSize(34, 34);
    m_addColorButton->setToolTip("Add DMC color");
    m_addColorButton->setAccessibleName("Add DMC color");
    m_addColorButton->setStyleSheet(addColorSwatchStyle());
    connect(m_addColorButton, &QPushButton::clicked, this, &MainWindow::openAddColorDialog);
    m_swatchGrid->addWidget(m_addColorButton, addIndex / SwatchColumns, addIndex % SwatchColumns);
    m_swatchGrid->setColumnStretch(SwatchColumns, 1);
}

void MainWindow::rebuildLegend()
{
    if (m_legendTable == nullptr) {
        return;
    }

    QVector<ProjectPaletteEntry> legendEntries = m_projectPalette;
    std::stable_sort(legendEntries.begin(), legendEntries.end(), [](const ProjectPaletteEntry &left, const ProjectPaletteEntry &right) {
        return DmcColorDatabase::codeComesBefore(left.code, right.code);
    });

    m_legendTable->setRowCount(0);
    m_legendTable->setRowCount(legendEntries.size());
    const QHash<QString, int> stitchCounts = m_canvas == nullptr
        ? QHash<QString, int>()
        : m_canvas->stitchCountsByColorHex();

    for (int row = 0; row < legendEntries.size(); ++row) {
        const ProjectPaletteEntry &entry = legendEntries[row];

        auto *chartCell = new QWidget(m_legendTable);
        auto *chartCellLayout = new QHBoxLayout(chartCell);
        chartCellLayout->setContentsMargins(0, 0, 0, 0);
        auto *chart = new QLabel(chartCell);
        chart->setFixedSize(30, 22);
        chart->setAlignment(Qt::AlignCenter);
        chart->setPixmap(symbolPreviewPixmap(entry, row, chart->size(), QColor("#6b7280")));
        chart->setToolTip(QString("%1 - %2").arg(dmcCodeText(entry), entry.name));
        chartCellLayout->addWidget(chart, 0, Qt::AlignCenter);
        m_legendTable->setCellWidget(row, 0, chartCell);

        auto *codeItem = new QTableWidgetItem(dmcCodeText(entry));
        m_legendTable->setItem(row, 1, codeItem);

        auto *nameItem = new QTableWidgetItem(entry.name);
        m_legendTable->setItem(row, 2, nameItem);

        const QString hex = QColor(entry.hex).name(QColor::HexRgb).toLower();
        auto *countItem = new QTableWidgetItem(QString::number(stitchCounts.value(hex, 0)));
        countItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_legendTable->setItem(row, 3, countItem);

        m_legendTable->setRowHeight(row, 28);
    }
}

void MainWindow::refreshProjectPaletteUi()
{
    if (m_projectPalette.isEmpty()) {
        resetProjectPalette();
    }

    if (m_selectedPaletteIndex < 0 || m_selectedPaletteIndex >= m_projectPalette.size()) {
        m_selectedPaletteIndex = 0;
    }

    rebuildPaletteSwatches();
    rebuildLegend();
    updateCanvasColorSymbols();
    updatePaletteSelection();
    updateSelectionStatus();
}

void MainWindow::updatePaletteSelection()
{
    if (m_projectPalette.isEmpty()) {
        return;
    }

    if (m_selectedPaletteIndex < 0 || m_selectedPaletteIndex >= m_projectPalette.size()) {
        m_selectedPaletteIndex = 0;
    }

    for (int index = 0; index < m_colorSwatches.size() && index < m_projectPalette.size(); ++index) {
        m_colorSwatches[index]->setStyleSheet(paletteSwatchStyle(m_projectPalette[index], index == m_selectedPaletteIndex));
        m_colorSwatches[index]->setIcon(transparentSymbolIcon(m_projectPalette[index], index, QSize(28, 28)));
    }

    const ProjectPaletteEntry &entry = m_projectPalette[m_selectedPaletteIndex];
    const QString toolTip = QString("%1 - %2").arg(dmcCodeText(entry), entry.name);

    if (m_selectedPreview != nullptr) {
        m_selectedPreview->setPixmap(symbolPreviewPixmap(entry, m_selectedPaletteIndex, m_selectedPreview->size(), QColor("#4b5563")));
        m_selectedPreview->setToolTip(toolTip);
        m_selectedPreview->setStyleSheet(QString());
    }

    if (m_selectedCodeValue != nullptr) {
        m_selectedCodeValue->setText(dmcCodeText(entry));
    }

    if (m_selectedNameValue != nullptr) {
        m_selectedNameValue->setText(entry.name);
    }

    if (m_selectedSymbolValue != nullptr) {
        m_selectedSymbolValue->setText(symbolForEntry(entry, m_selectedPaletteIndex));
    }

    if (m_removeColorButton != nullptr) {
        m_removeColorButton->setEnabled(m_projectPalette.size() > 1);
    }
}

void MainWindow::updateCanvasColorSymbols()
{
    if (m_canvas == nullptr) {
        return;
    }

    QHash<QString, QString> colorSymbols;
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        const ProjectPaletteEntry &entry = m_projectPalette[index];
        addColorSymbol(colorSymbols, entry.hex, entry.symbol, index);
    }
    int aliasIndex = 0;
    for (const auto &alias : LegacyColorSymbolAliases) {
        addColorSymbol(colorSymbols, alias.hex, QString::fromUtf8(alias.symbol), aliasIndex);
        ++aliasIndex;
    }
    m_canvas->setColorSymbols(colorSymbols);
}

void MainWindow::updateSelectionStatus()
{
    if (m_canvas != nullptr && m_canvas->hasFloatingPaste()) {
        statusBar()->showMessage(
            m_canvas->floatingPasteIsSelectionMove()
                ? QStringLiteral("Moving selection: drag or arrow keys to move, Enter to place, Esc to cancel")
                : QStringLiteral("Floating paste: drag or arrow keys to move, Enter to place, Esc to cancel")
        );
        return;
    }

    if (m_canvas != nullptr && m_canvas->hasSelection()) {
        const QSize size = m_canvas->selectionSize();
        statusBar()->showMessage(QStringLiteral("Selection: %1 × %2").arg(size.width()).arg(size.height()));
        return;
    }

    statusBar()->showMessage(QString("Selected: %1 | Tool: %2").arg(m_selectedColorText, m_selectedToolName));
}

void MainWindow::updateEditActions()
{
    const bool hasCanvas = m_canvas != nullptr;
    const bool hasSelection = hasCanvas && m_canvas->hasSelection();
    const bool hasFloatingPaste = hasCanvas && m_canvas->hasFloatingPaste();
    bool hasClipboardImage = false;
    if (const QClipboard *clipboard = QApplication::clipboard()) {
        const QMimeData *mimeData = clipboard->mimeData(QClipboard::Clipboard);
        hasClipboardImage = mimeData != nullptr && mimeData->hasImage();
    }
    const bool hasPasteSource = m_clipboard.isValid() || hasClipboardImage;

    if (m_copyAction != nullptr) {
        m_copyAction->setEnabled(hasSelection && !hasFloatingPaste);
    }

    if (m_cutAction != nullptr) {
        m_cutAction->setEnabled(hasSelection && !hasFloatingPaste);
    }

    if (m_deleteAction != nullptr) {
        m_deleteAction->setEnabled(hasSelection && !hasFloatingPaste);
    }

    if (m_clearSelectionAction != nullptr) {
        m_clearSelectionAction->setEnabled(hasSelection || hasFloatingPaste);
    }

    if (m_pasteAction != nullptr) {
        m_pasteAction->setEnabled(hasPasteSource);
    }
}

void MainWindow::updateWindowTitle()
{
    QString title = AppTitle;
    if (!m_currentFilePath.isEmpty()) {
        title = QString("%1 - %2").arg(AppTitle, QFileInfo(m_currentFilePath).fileName());
    }

    if (m_isDirty) {
        title += " *";
    }

    setWindowTitle(title);
}

void MainWindow::setProjectDirty(bool dirty)
{
    if (m_isDirty == dirty) {
        return;
    }

    m_isDirty = dirty;
    updateWindowTitle();
}

bool MainWindow::maybeSaveUnsavedChanges()
{
    if (m_canvas != nullptr && m_canvas->hasFloatingPaste()) {
        QMessageBox::warning(
            this,
            "Floating Paste Active",
            "Commit or cancel the floating paste before continuing."
        );
        return false;
    }

    if (!m_isDirty) {
        return true;
    }

    QMessageBox messageBox(this);
    messageBox.setIcon(QMessageBox::Warning);
    messageBox.setWindowTitle("Unsaved Changes");
    messageBox.setText("The current pattern has unsaved changes.");
    messageBox.setInformativeText("Save your changes before continuing?");

    QPushButton *saveButton = messageBox.addButton("Save", QMessageBox::AcceptRole);
    QPushButton *discardButton = messageBox.addButton("Discard", QMessageBox::DestructiveRole);
    QPushButton *cancelButton = messageBox.addButton("Cancel", QMessageBox::RejectRole);
    messageBox.setDefaultButton(saveButton);
    messageBox.setEscapeButton(cancelButton);
    messageBox.exec();

    if (messageBox.clickedButton() == saveButton) {
        return saveCurrentProject();
    }

    return messageBox.clickedButton() == discardButton;
}

int MainWindow::findPaletteEntryByCode(const QString &code) const
{
    const QString targetCode = normalizedCode(code);
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        if (normalizedCode(m_projectPalette[index].code) == targetCode) {
            return index;
        }
    }

    return -1;
}

int MainWindow::findPaletteEntryByHex(const QString &hex) const
{
    const QString targetHex = normalizedHex(hex);
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        if (normalizedHex(m_projectPalette[index].hex) == targetHex) {
            return index;
        }
    }

    return -1;
}

bool MainWindow::symbolIsInUse(const QString &symbol) const
{
    const QString normalizedSymbol = normalizedSymbolToken(symbol, 0);
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        if (normalizedSymbolToken(m_projectPalette[index].symbol, index) == normalizedSymbol) {
            return true;
        }
    }

    return false;
}

QString MainWindow::uniquePasteCode(const QString &preferredCode, const QString &hex) const
{
    QString baseCode = preferredCode.trimmed();
    if (baseCode.isEmpty() || findPaletteEntryByCode(baseCode) >= 0) {
        baseCode = QString("HEX%1").arg(normalizedHex(hex).mid(1));
    }

    QString candidate = baseCode;
    int suffix = 2;
    while (findPaletteEntryByCode(candidate) >= 0) {
        candidate = QString("%1-%2").arg(baseCode).arg(suffix);
        ++suffix;
    }

    return candidate;
}

QString MainWindow::nextAvailableSymbol() const
{
    QSet<QString> usedSymbols;
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        usedSymbols.insert(normalizedSymbolToken(m_projectPalette[index].symbol, index));
    }

    return nextAvailableSymbolFrom(usedSymbols);
}

QJsonArray MainWindow::paletteToJson() const
{
    QJsonArray palette;

    for (int index = 0; index < m_projectPalette.size(); ++index) {
        const ProjectPaletteEntry &entry = m_projectPalette[index];
        QJsonObject object;
        object["code"] = entry.code;
        object["name"] = entry.name;
        object["hex"] = entry.hex;
        object["symbol"] = normalizedSymbolToken(entry.symbol, index);
        palette.append(object);
    }

    return palette;
}

QVector<ProjectPaletteEntry> MainWindow::paletteFromJson(const QJsonObject &object) const
{
    const QJsonValue paletteValue = object.value(ProjectPaletteKey);
    if (!paletteValue.isArray()) {
        return starterProjectPalette();
    }

    QVector<ProjectPaletteEntry> entries;
    QSet<QString> usedCodes;
    QSet<QString> usedSymbols;

    const QJsonArray palette = paletteValue.toArray();
    for (const QJsonValue &value : palette) {
        if (!value.isObject()) {
            continue;
        }

        const QJsonObject entryObject = value.toObject();
        const QString code = entryObject.value("code").toString().trimmed();
        QString name = entryObject.value("name").toString().trimmed();
        const QString hex = normalizedHex(entryObject.value("hex").toString());
        const QString rawSymbol = entryObject.value("symbol").toString().trimmed();
        QString symbol = normalizedSymbolToken(rawSymbol, entries.size());

        if (code.isEmpty() || hex.isEmpty()) {
            continue;
        }

        if (name.isEmpty()) {
            name = code;
        }

        const QString normalizedEntryCode = normalizedCode(code);
        if (usedCodes.contains(normalizedEntryCode)) {
            continue;
        }

        if (usedSymbols.contains(symbol)) {
            symbol = nextAvailableSymbolFrom(usedSymbols);
        }

        entries.append({code, name, hex, symbol});
        usedCodes.insert(normalizedEntryCode);
        usedSymbols.insert(symbol);
    }

    if (entries.isEmpty()) {
        return starterProjectPalette();
    }

    return entries;
}

void MainWindow::setupMenus()
{
    auto *fileMenu = menuBar()->addMenu("&File");

    auto *newAction = fileMenu->addAction("&New Pattern...");
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &MainWindow::newPattern);

    auto *openAction = fileMenu->addAction("&Open...");
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &MainWindow::openPattern);

    auto *importImageAction = fileMenu->addAction("&Import Image...");
    connect(importImageAction, &QAction::triggered, this, &MainWindow::importImage);

    fileMenu->addSeparator();

    auto *saveAction = fileMenu->addAction("&Save");
    saveAction->setShortcut(QKeySequence::Save);
    connect(saveAction, &QAction::triggered, this, &MainWindow::savePattern);

    auto *saveAsAction = fileMenu->addAction("Save &As...");
    saveAsAction->setShortcut(QKeySequence::SaveAs);
    connect(saveAsAction, &QAction::triggered, this, &MainWindow::savePatternAs);

    auto *exportPrintablePdfAction = fileMenu->addAction("Export &Printable PDF...");
    connect(exportPrintablePdfAction, &QAction::triggered, this, &MainWindow::exportPrintablePdf);

    auto *exportPatternKeeperPdfAction = fileMenu->addAction("Export Pattern &Keeper PDF...");
    connect(exportPatternKeeperPdfAction, &QAction::triggered, this, &MainWindow::exportPatternKeeperPdf);

    fileMenu->addSeparator();

    auto *quitAction = fileMenu->addAction("&Quit");
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    auto *editMenu = menuBar()->addMenu("&Edit");

    m_undoAction = editMenu->addAction("&Undo");
    m_undoAction->setShortcut(QKeySequence::Undo);
    connect(m_undoAction, &QAction::triggered, this, &MainWindow::undo);

    m_redoAction = editMenu->addAction("&Redo");
    m_redoAction->setShortcuts({QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")});
    connect(m_redoAction, &QAction::triggered, this, &MainWindow::redo);

    editMenu->addSeparator();

    auto *selectAllAction = editMenu->addAction("Select &All");
    selectAllAction->setShortcut(QKeySequence::SelectAll);
    connect(selectAllAction, &QAction::triggered, this, &MainWindow::selectAll);

    m_clearSelectionAction = editMenu->addAction("Clear Selection");
    m_clearSelectionAction->setShortcuts({QKeySequence("Ctrl+D"), QKeySequence(Qt::Key_Escape)});
    connect(m_clearSelectionAction, &QAction::triggered, this, &MainWindow::clearSelection);

    editMenu->addSeparator();

    m_copyAction = editMenu->addAction("&Copy");
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, this, &MainWindow::copySelection);

    m_cutAction = editMenu->addAction("Cu&t");
    m_cutAction->setShortcut(QKeySequence::Cut);
    connect(m_cutAction, &QAction::triggered, this, &MainWindow::cutSelection);

    m_pasteAction = editMenu->addAction("&Paste");
    m_pasteAction->setShortcut(QKeySequence::Paste);
    connect(m_pasteAction, &QAction::triggered, this, &MainWindow::pasteClipboard);

    auto *pasteImageAction = editMenu->addAction("Paste Image from Clipboard...");
    connect(pasteImageAction, &QAction::triggered, this, &MainWindow::pasteImageFromClipboard);

    editMenu->addSeparator();

    auto *cropAction = editMenu->addAction("Crop to Selection");
    connect(cropAction, &QAction::triggered, this, &MainWindow::cropToSelection);

    m_deleteAction = editMenu->addAction("&Delete Selection");
    m_deleteAction->setShortcut(QKeySequence::Delete);
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::deleteSelection);

    auto *viewMenu = menuBar()->addMenu("&View");

    m_zoomInAction = viewMenu->addAction("Zoom &In");
    m_zoomInAction->setShortcut(QKeySequence("Ctrl++"));
    m_zoomInAction->setIconText("+");
    m_zoomInAction->setToolTip("Zoom In (Ctrl++)");
    connect(m_zoomInAction, &QAction::triggered, this, &MainWindow::zoomIn);

    m_zoomOutAction = viewMenu->addAction("Zoom &Out");
    m_zoomOutAction->setShortcut(QKeySequence("Ctrl+-"));
    m_zoomOutAction->setIconText("-");
    m_zoomOutAction->setToolTip("Zoom Out (Ctrl+-)");
    connect(m_zoomOutAction, &QAction::triggered, this, &MainWindow::zoomOut);

    m_resetZoomAction = viewMenu->addAction("&Reset Zoom");
    m_resetZoomAction->setShortcut(QKeySequence("Ctrl+0"));
    m_resetZoomAction->setIconText("100%");
    m_resetZoomAction->setToolTip("Reset Zoom (Ctrl+0)");
    connect(m_resetZoomAction, &QAction::triggered, this, &MainWindow::resetZoom);
}

void MainWindow::zoomIn()
{
    if (m_canvas == nullptr) {
        return;
    }

    m_canvas->zoomIn();
    updateZoomUi();
    statusBar()->showMessage(QString("Zoom: %1%").arg(m_canvas->zoomPercent()), 2000);
}

void MainWindow::zoomOut()
{
    if (m_canvas == nullptr) {
        return;
    }

    m_canvas->zoomOut();
    updateZoomUi();
    statusBar()->showMessage(QString("Zoom: %1%").arg(m_canvas->zoomPercent()), 2000);
}

void MainWindow::resetZoom()
{
    if (m_canvas == nullptr) {
        return;
    }

    m_canvas->resetZoom();
    updateZoomUi();
    statusBar()->showMessage(QString("Zoom: %1%").arg(m_canvas->zoomPercent()), 2000);
}

void MainWindow::updateZoomUi()
{
    if (m_canvas == nullptr) {
        return;
    }

    const int zoomPercent = m_canvas->zoomPercent();
    if (m_zoomLabel != nullptr) {
        m_zoomLabel->setText(QString("%1%").arg(zoomPercent));
    }

    if (m_zoomInAction != nullptr) {
        m_zoomInAction->setEnabled(zoomPercent < MaxZoomPercent);
    }

    if (m_zoomOutAction != nullptr) {
        m_zoomOutAction->setEnabled(zoomPercent > MinZoomPercent);
    }

    if (m_resetZoomAction != nullptr) {
        m_resetZoomAction->setEnabled(zoomPercent != DefaultZoomPercent);
    }
}

void MainWindow::undo()
{
    if (m_canvas != nullptr && m_canvas->hasFloatingPaste()) {
        cancelFloatingPaste();
        return;
    }

    if (m_undoStack.isEmpty()) {
        return;
    }

    const ProjectSnapshot snapshot = m_undoStack.takeLast();
    m_redoStack.append(projectSnapshot());
    restoreProjectSnapshot(snapshot);
    updateHistoryActions();
    setProjectDirty(true);
    statusBar()->showMessage("Undo");
}

void MainWindow::redo()
{
    if (m_canvas != nullptr && m_canvas->hasFloatingPaste()) {
        cancelFloatingPaste();
        return;
    }

    if (m_redoStack.isEmpty()) {
        return;
    }

    const ProjectSnapshot snapshot = m_redoStack.takeLast();
    m_undoStack.append(projectSnapshot());
    restoreProjectSnapshot(snapshot);
    updateHistoryActions();
    setProjectDirty(true);
    statusBar()->showMessage("Redo");
}

void MainWindow::copySelection()
{
    copySelectionToClipboard();
}

void MainWindow::selectAll()
{
    if (m_canvas == nullptr) {
        return;
    }

    if (m_canvas->hasFloatingPaste()) {
        cancelFloatingPaste();
    }

    m_canvas->selectAll();
    updateSelectionStatus();
}

void MainWindow::clearSelection()
{
    if (m_canvas == nullptr) {
        return;
    }

    if (m_canvas->hasFloatingPaste()) {
        cancelFloatingPaste();
        return;
    }

    if (!m_canvas->hasSelection()) {
        statusBar()->showMessage("No selection to clear");
        return;
    }

    m_canvas->clearSelection();
    updateSelectionStatus();
}

void MainWindow::cropToSelection()
{
    if (m_canvas == nullptr) {
        return;
    }

    if (!m_canvas->hasSelection()) {
        QMessageBox::information(this, "Crop to Selection", "Select an area before cropping the pattern.");
        return;
    }

    const QRect selection = m_canvas->selectionRect();
    const StitchCanvas::CellBlock block = m_canvas->selectedCellBlock();
    const StitchCanvas::PatternSnapshot snapshot = m_canvas->patternSnapshot();
    if (!block.isValid() || !snapshot.isValid()) {
        QMessageBox::warning(this, "Crop to Selection", "The current selection cannot be cropped.");
        return;
    }

    if (selection == QRect(0, 0, snapshot.width, snapshot.height)) {
        statusBar()->showMessage("Selection already covers the full pattern");
        return;
    }

    pushUndoSnapshot();
    if (!m_canvas->setPatternFromCells(block.width, block.height, block.cells)) {
        popUndoSnapshot();
        QMessageBox::warning(this, "Crop to Selection", "Could not crop the pattern to the current selection.");
        return;
    }

    setProjectDirty(true);
    statusBar()->showMessage(QString("Cropped pattern to %1 x %2 stitches").arg(block.width).arg(block.height));
}

void MainWindow::cutSelection()
{
    if (!copySelectionToClipboard()) {
        return;
    }

    if (!cellBlockHasStitches(m_clipboard.cells)) {
        statusBar()->showMessage("Selection copied; no stitched cells to clear");
        return;
    }

    pushUndoSnapshot();
    const bool changed = m_canvas->clearSelectedCells();
    statusBar()->showMessage(changed ? "Selection cut" : "Selection copied; no stitched cells to clear");
}

void MainWindow::pasteClipboard()
{
    if (m_canvas == nullptr) {
        return;
    }

    if (!m_clipboard.isValid()) {
        if (!clipboardImage().isNull()) {
            pasteImageFromClipboard();
            return;
        }

        statusBar()->showMessage("No copied selection or clipboard image to paste");
        return;
    }

    StitchCanvas::CellBlock block;
    block.width = m_clipboard.width;
    block.height = m_clipboard.height;
    block.cells = m_clipboard.cells;

    startFloatingPaste(block, pasteTargetCell(), m_clipboard.paletteEntries);
    statusBar()->showMessage("Floating paste: drag or arrow keys to move, Enter to place, Esc to cancel");
}

void MainWindow::pasteImageFromClipboard()
{
    if (m_canvas == nullptr) {
        return;
    }

    const QImage image = clipboardImage();
    if (image.isNull()) {
        QMessageBox::information(
            this,
            "Paste Image from Clipboard",
            "The clipboard does not contain an image."
        );
        return;
    }

    const QPoint targetCell = pasteTargetCell();

    ImportImageDialog dialog(
        image.width(),
        image.height(),
        MaxPatternSize,
        [this, &image](const ImportImageSettings &settings) {
            const ImportConversionResult result = convertImportedImage(image, settings);
            if (!result.isValid) {
                return ImportPreviewData{false, QImage(), QString(), result.errorText};
            }

            const QString summary = QString(
                "%1 x %2 stitches\n"
                "Mode: %3\n"
                "Colors used: %4\n"
                "Empty cells: %5"
            ).arg(result.width)
                .arg(result.height)
                .arg(importModeText(settings.paletteMode))
                .arg(result.colorCount)
                .arg(result.emptyCount);

            return ImportPreviewData{true, result.previewImage, summary, QString()};
        },
        this
    );
    dialog.setWindowTitle("Paste Image from Clipboard");
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const ImportConversionResult result = convertImportedImage(image, dialog.settings());
    if (!result.isValid) {
        QMessageBox::warning(this, "Paste Image from Clipboard", result.errorText);
        return;
    }

    StitchCanvas::CellBlock block;
    block.width = result.width;
    block.height = result.height;
    block.cells = result.cells;

    startFloatingPaste(block, targetCell, paletteEntriesUsedByCells(result.paletteEntries, result.cells));
    statusBar()->showMessage("Floating paste: drag or arrow keys to move, Enter to place, Esc to cancel");
}

QPoint MainWindow::pasteTargetCell() const
{
    if (m_canvas == nullptr) {
        return QPoint(0, 0);
    }

    if (m_canvas->hasSelection()) {
        return m_canvas->selectionRect().topLeft();
    }

    if (m_canvas->hasLastClickedCell()) {
        return m_canvas->lastClickedCell();
    }

    return QPoint(0, 0);
}

void MainWindow::startFloatingPaste(
    const StitchCanvas::CellBlock &block,
    const QPoint &topLeft,
    const QVector<ProjectPaletteEntry> &paletteEntries
)
{
    if (m_canvas == nullptr || !block.isValid()) {
        return;
    }

    if (m_canvas->hasFloatingPaste()) {
        m_canvas->cancelFloatingPaste();
    }

    m_floatingPastePaletteEntries = paletteEntries;
    m_canvas->startFloatingPaste(block, topLeft);
    selectTool(StitchCanvas::Tool::Move, QStringLiteral("Move"));
    updateEditActions();
}

void MainWindow::commitFloatingPaste()
{
    if (m_canvas == nullptr || !m_canvas->hasFloatingPaste()) {
        return;
    }

    const bool movingSelection = m_canvas->floatingPasteIsSelectionMove();
    pushUndoSnapshot();

    bool paletteChanged = false;
    QString paletteError;
    if (!addMissingPaletteEntries(m_floatingPastePaletteEntries, &paletteChanged, &paletteError)) {
        popUndoSnapshot();
        QMessageBox::warning(
            this,
            "Commit Paste Failed",
            paletteError.isEmpty()
                ? QString("Could not add the project colors needed for the pasted cells.")
                : paletteError
        );
        return;
    }

    const bool cellsChanged = m_canvas->commitFloatingPaste();
    m_floatingPastePaletteEntries.clear();

    if (!paletteChanged && !cellsChanged) {
        popUndoSnapshot();
        statusBar()->showMessage(movingSelection ? "Selection move committed; no pattern changes" : "Floating paste committed; no pattern changes");
        return;
    }

    if (paletteChanged) {
        setProjectDirty(true);
    }
    statusBar()->showMessage(movingSelection ? "Selection moved" : "Floating paste committed");
}

void MainWindow::cancelFloatingPaste()
{
    if (m_canvas == nullptr || !m_canvas->hasFloatingPaste()) {
        m_floatingPastePaletteEntries.clear();
        return;
    }

    const bool movingSelection = m_canvas->floatingPasteIsSelectionMove();
    m_canvas->cancelFloatingPaste();
    m_floatingPastePaletteEntries.clear();
    statusBar()->showMessage(movingSelection ? "Selection move canceled" : "Floating paste canceled");
}

void MainWindow::deleteSelection()
{
    if (m_canvas != nullptr && m_canvas->hasFloatingPaste()) {
        cancelFloatingPaste();
        return;
    }

    if (!m_canvas->hasSelection()) {
        statusBar()->showMessage("No selection to delete");
        return;
    }

    const StitchCanvas::CellBlock block = m_canvas->selectedCellBlock();
    if (!cellBlockHasStitches(block.cells)) {
        statusBar()->showMessage("Selection already empty");
        return;
    }

    pushUndoSnapshot();
    const bool changed = m_canvas->clearSelectedCells();
    statusBar()->showMessage(changed ? "Selection cleared" : "Selection already empty");
}

bool MainWindow::copySelectionToClipboard()
{
    if (!m_canvas->hasSelection()) {
        statusBar()->showMessage("No selection to copy");
        return false;
    }

    const StitchCanvas::CellBlock block = m_canvas->selectedCellBlock();
    if (!block.isValid()) {
        statusBar()->showMessage("No selection to copy");
        return false;
    }

    m_clipboard = CopiedCellBlock();
    m_clipboard.width = block.width;
    m_clipboard.height = block.height;
    m_clipboard.cells = block.cells;

    QSet<QString> copiedHexes;
    for (const QColor &cellColor : m_clipboard.cells) {
        if (cellColor.isValid()) {
            copiedHexes.insert(normalizedHex(cellColor.name(QColor::HexRgb)));
        }
    }

    for (const ProjectPaletteEntry &entry : m_projectPalette) {
        if (copiedHexes.contains(normalizedHex(entry.hex))) {
            m_clipboard.paletteEntries.append(entry);
        }
    }

    statusBar()->showMessage(
        QString("Copied %1 x %2 selection").arg(m_clipboard.width).arg(m_clipboard.height)
    );
    updateEditActions();
    return true;
}

QImage MainWindow::clipboardImage() const
{
    const QClipboard *clipboard = QApplication::clipboard();
    if (clipboard == nullptr) {
        return QImage();
    }

    const QMimeData *mimeData = clipboard->mimeData(QClipboard::Clipboard);
    if (mimeData == nullptr) {
        return QImage();
    }

    if (mimeData->hasImage()) {
        const QVariant imageData = mimeData->imageData();
        if (imageData.canConvert<QImage>()) {
            const QImage image = qvariant_cast<QImage>(imageData);
            if (!image.isNull()) {
                return image;
            }
        }

        if (imageData.canConvert<QPixmap>()) {
            const QImage image = qvariant_cast<QPixmap>(imageData).toImage();
            if (!image.isNull()) {
                return image;
            }
        }
    }

    for (const QString &format : mimeData->formats()) {
        if (!format.startsWith("image/", Qt::CaseInsensitive)) {
            continue;
        }

        QImage image;
        if (image.loadFromData(mimeData->data(format))) {
            return image;
        }
    }

    return QImage();
}

bool MainWindow::addMissingPaletteEntries(
    const QVector<ProjectPaletteEntry> &entries,
    bool *changed,
    QString *errorMessage
)
{
    if (changed != nullptr) {
        *changed = false;
    }
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    QSet<QString> existingHexes;
    QSet<QString> usedCodes;
    QSet<QString> usedSymbols;
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        const ProjectPaletteEntry &entry = m_projectPalette[index];
        existingHexes.insert(normalizedHex(entry.hex));
        usedCodes.insert(normalizedCode(entry.code));
        usedSymbols.insert(normalizedSymbolToken(entry.symbol, index));
    }

    QVector<ProjectPaletteEntry> additions;
    for (const ProjectPaletteEntry &sourceEntry : entries) {
        const QString hex = normalizedHex(sourceEntry.hex);
        if (hex.isEmpty() || existingHexes.contains(hex)) {
            continue;
        }

        ProjectPaletteEntry entry = sourceEntry;
        entry.hex = hex;

        QString code = entry.code.trimmed();
        if (code.isEmpty() || usedCodes.contains(normalizedCode(code))) {
            code = QString("HEX%1").arg(hex.mid(1));
        }

        const QString baseCode = code;
        int suffix = 2;
        while (usedCodes.contains(normalizedCode(code))) {
            code = QString("%1-%2").arg(baseCode).arg(suffix);
            ++suffix;
        }
        entry.code = code;

        entry.name = entry.name.trimmed();
        if (entry.name.isEmpty()) {
            entry.name = QString("Pasted %1").arg(hex);
        }

        entry.symbol = normalizedSymbolToken(entry.symbol, m_projectPalette.size() + additions.size());
        if (usedSymbols.contains(entry.symbol)) {
            entry.symbol = nextAvailableSymbolFrom(usedSymbols);
        }

        additions.append(entry);
        existingHexes.insert(hex);
        usedCodes.insert(normalizedCode(entry.code));
        usedSymbols.insert(entry.symbol);
    }

    if (additions.isEmpty()) {
        return true;
    }

    for (const ProjectPaletteEntry &entry : additions) {
        m_projectPalette.append(entry);
    }

    refreshProjectPaletteUi();
    selectPaletteEntry(m_selectedPaletteIndex);

    if (changed != nullptr) {
        *changed = true;
    }
    return true;
}

void MainWindow::pushUndoSnapshot()
{
    const ProjectSnapshot snapshot = projectSnapshot();
    if (!snapshot.isValid()) {
        return;
    }

    m_undoStack.append(snapshot);
    while (m_undoStack.size() > UndoHistoryLimit) {
        m_undoStack.removeFirst();
    }

    m_redoStack.clear();
    updateHistoryActions();
}

void MainWindow::popUndoSnapshot()
{
    if (!m_undoStack.isEmpty()) {
        m_undoStack.removeLast();
    }
    updateHistoryActions();
}

void MainWindow::clearUndoHistory()
{
    m_undoStack.clear();
    m_redoStack.clear();
    updateHistoryActions();
}

void MainWindow::updateHistoryActions()
{
    if (m_undoAction != nullptr) {
        m_undoAction->setEnabled(!m_undoStack.isEmpty());
    }

    if (m_redoAction != nullptr) {
        m_redoAction->setEnabled(!m_redoStack.isEmpty());
    }
}

void MainWindow::handleCanvasCellsChanged()
{
    rebuildLegend();
    if (!m_isLoadingProject) {
        setProjectDirty(true);
    }
}

ProjectSnapshot MainWindow::projectSnapshot() const
{
    ProjectSnapshot snapshot;
    if (m_canvas != nullptr) {
        snapshot.pattern = m_canvas->patternSnapshot();
    }
    snapshot.palette = m_projectPalette;
    snapshot.selectedPaletteIndex = m_selectedPaletteIndex;
    return snapshot;
}

void MainWindow::restoreProjectSnapshot(const ProjectSnapshot &snapshot)
{
    if (!snapshot.isValid()) {
        return;
    }

    m_projectPalette = snapshot.palette;
    m_selectedPaletteIndex = snapshot.selectedPaletteIndex;
    if (m_selectedPaletteIndex < 0 || m_selectedPaletteIndex >= m_projectPalette.size()) {
        m_selectedPaletteIndex = 0;
    }

    if (m_canvas != nullptr) {
        m_canvas->restorePatternSnapshot(snapshot.pattern);
    }

    refreshProjectPaletteUi();
    selectPaletteEntry(m_selectedPaletteIndex);
}

void MainWindow::newPattern()
{
    if (!maybeSaveUnsavedChanges()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("New Pattern");

    auto *layout = new QFormLayout(&dialog);

    auto *widthSpinBox = new QSpinBox(&dialog);
    widthSpinBox->setRange(1, MaxPatternSize);
    widthSpinBox->setValue(DefaultPatternSize);

    auto *heightSpinBox = new QSpinBox(&dialog);
    heightSpinBox->setRange(1, MaxPatternSize);
    heightSpinBox->setValue(DefaultPatternSize);

    layout->addRow("&Width:", widthSpinBox);
    layout->addRow("&Height:", heightSpinBox);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_canvas->resizePattern(widthSpinBox->value(), heightSpinBox->value());
    resetProjectPalette();
    refreshProjectPaletteUi();
    selectPaletteEntry(0);
    clearUndoHistory();
    m_currentFilePath.clear();
    setProjectDirty(true);
    updateWindowTitle();
    statusBar()->showMessage(
        QString("New %1 x %2 pattern").arg(widthSpinBox->value()).arg(heightSpinBox->value())
    );
}

void MainWindow::importImage()
{
    if (m_canvas == nullptr) {
        return;
    }

    if (!maybeSaveUnsavedChanges()) {
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(
        this,
        "Import Image",
        QString(),
        "Images (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff);;All Files (*)"
    );

    if (filePath.isEmpty()) {
        return;
    }

    QImage image(filePath);
    if (image.isNull()) {
        QMessageBox::warning(this, "Import Image Failed", "Could not load the selected image.");
        return;
    }

    ImportImageDialog dialog(
        image.width(),
        image.height(),
        MaxPatternSize,
        [this, &image](const ImportImageSettings &settings) {
            const ImportConversionResult result = convertImportedImage(image, settings);
            if (!result.isValid) {
                return ImportPreviewData{false, QImage(), QString(), result.errorText};
            }

            const QString summary = QString(
                "%1 x %2 stitches\n"
                "Mode: %3\n"
                "Colors used: %4\n"
                "Empty cells: %5"
            ).arg(result.width)
                .arg(result.height)
                .arg(importModeText(settings.paletteMode))
                .arg(result.colorCount)
                .arg(result.emptyCount);

            return ImportPreviewData{true, result.previewImage, summary, QString()};
        },
        this
    );
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const ImportConversionResult result = convertImportedImage(image, dialog.settings());
    if (!result.isValid) {
        QMessageBox::warning(this, "Import Image Failed", result.errorText);
        return;
    }

    const QString replaceMessage = result.replacesPalette
        ? "Importing an image will replace the current pattern and project palette, then clear undo/redo history. Continue?"
        : "Importing an image will replace the current pattern and clear undo/redo history. Continue?";
    const QMessageBox::StandardButton response = QMessageBox::warning(
        this,
        "Replace Pattern",
        replaceMessage,
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel
    );

    if (response != QMessageBox::Yes) {
        return;
    }

    if (!m_canvas->setPatternFromCells(result.width, result.height, result.cells)) {
        QMessageBox::warning(this, "Import Image Failed", "Could not create a pattern from the selected image.");
        return;
    }

    if (result.replacesPalette) {
        m_projectPalette = result.paletteEntries;
        m_selectedPaletteIndex = 0;
        refreshProjectPaletteUi();
        selectPaletteEntry(0);
    }

    clearUndoHistory();
    m_currentFilePath.clear();
    setProjectDirty(true);
    updateWindowTitle();
    statusBar()->showMessage(QString("Imported image as %1 x %2 pattern").arg(result.width).arg(result.height));
}

void MainWindow::openPattern()
{
    if (!maybeSaveUnsavedChanges()) {
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(
        this,
        "Open Pattern",
        QString(),
        "Cross Stitch Pattern (*.json)"
    );

    if (filePath.isEmpty()) {
        return;
    }

    if (readPatternFile(filePath)) {
        m_currentFilePath = filePath;
        setProjectDirty(false);
        updateWindowTitle();
        statusBar()->showMessage("Pattern opened");
    }
}

void MainWindow::savePattern()
{
    saveCurrentProject();
}

void MainWindow::savePatternAs()
{
    saveProjectAs();
}

bool MainWindow::saveCurrentProject()
{
    if (!ensureNoFloatingPasteForSave()) {
        return false;
    }

    if (m_currentFilePath.isEmpty()) {
        return saveProjectAs();
    }

    if (!writePatternFile(m_currentFilePath)) {
        return false;
    }

    setProjectDirty(false);
    updateWindowTitle();
    statusBar()->showMessage("Pattern saved");
    return true;
}

bool MainWindow::saveProjectAs()
{
    if (!ensureNoFloatingPasteForSave()) {
        return false;
    }

    const QString filePath = QFileDialog::getSaveFileName(
        this,
        "Save Pattern",
        QString(),
        "Cross Stitch Pattern (*.json)"
    );

    if (filePath.isEmpty()) {
        return false;
    }

    QString finalPath = filePath;
    if (!finalPath.endsWith(".json", Qt::CaseInsensitive)) {
        finalPath += ".json";
    }

    if (!writePatternFile(finalPath)) {
        return false;
    }

    m_currentFilePath = finalPath;
    setProjectDirty(false);
    updateWindowTitle();
    statusBar()->showMessage("Pattern saved");
    return true;
}

bool MainWindow::ensureNoFloatingPasteForSave()
{
    if (m_canvas == nullptr || !m_canvas->hasFloatingPaste()) {
        return true;
    }

    QMessageBox::warning(
        this,
        "Save Pattern",
        "Commit or cancel the floating paste before saving."
    );
    return false;
}

void MainWindow::exportPrintablePdf()
{
    exportPdf(PdfExportMode::Printable);
}

void MainWindow::exportPatternKeeperPdf()
{
    exportPdf(PdfExportMode::PatternKeeper);
}

void MainWindow::exportPdf(PdfExportMode mode)
{
    if (m_canvas == nullptr) {
        return;
    }

    if (m_canvas->hasFloatingPaste()) {
        QMessageBox::warning(
            this,
            "Export PDF",
            "Commit or cancel the floating paste before exporting."
        );
        return;
    }

    const StitchCanvas::PatternSnapshot snapshot = m_canvas->patternSnapshot();
    if (!snapshot.isValid()) {
        QMessageBox::warning(this, "Export PDF Failed", "There is no valid pattern to export.");
        return;
    }

    const QString dialogTitle = mode == PdfExportMode::PatternKeeper
        ? QStringLiteral("Export Pattern Keeper PDF")
        : QStringLiteral("Export Printable PDF");

    const QString filePath = QFileDialog::getSaveFileName(
        this,
        dialogTitle,
        QString(),
        "PDF Files (*.pdf)"
    );

    if (filePath.isEmpty()) {
        return;
    }

    QString finalPath = filePath;
    if (!finalPath.endsWith(".pdf", Qt::CaseInsensitive)) {
        finalPath += ".pdf";
    }

    const QString title = m_currentFilePath.isEmpty()
        ? QString("CrossStitchEditor Pattern")
        : QFileInfo(m_currentFilePath).completeBaseName();

    QVector<PdfPaletteEntry> pdfPalette;
    pdfPalette.reserve(m_projectPalette.size());
    for (int index = 0; index < m_projectPalette.size(); ++index) {
        const ProjectPaletteEntry &entry = m_projectPalette[index];
        pdfPalette.append({entry.code, entry.name, entry.hex, normalizedSymbolToken(entry.symbol, index)});
    }

    QString errorMessage;
    if (!PdfExporter::exportPattern(finalPath, title, AppVersion, snapshot, pdfPalette, mode, &errorMessage)) {
        QMessageBox::warning(
            this,
            "Export PDF Failed",
            errorMessage.isEmpty() ? QString("Could not create the PDF file.") : errorMessage
        );
        return;
    }

    const QString statusPrefix = mode == PdfExportMode::PatternKeeper
        ? QStringLiteral("Exported Pattern Keeper PDF")
        : QStringLiteral("Exported printable PDF");
    statusBar()->showMessage(QString("%1: %2").arg(statusPrefix, finalPath));
}

bool MainWindow::writePatternFile(const QString &filePath)
{
    QFile file(filePath);

    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, "Save Failed", "Could not write pattern file.");
        return false;
    }

    QJsonObject object = m_canvas->toJson();
    object["version"] = AppVersion;
    object[ProjectPaletteKey] = paletteToJson();

    const QJsonDocument document(object);
    file.write(document.toJson(QJsonDocument::Indented));
    return true;
}

ImportConversionResult MainWindow::convertImportedImage(const QImage &image, const ImportImageSettings &settings) const
{
    ImportConversionResult result;
    result.width = settings.targetWidth;
    result.height = settings.targetHeight;
    result.replacesPalette = settings.paletteMode != ImportPaletteMode::UseCurrentPalette;

    if (settings.targetWidth <= 0 || settings.targetHeight <= 0) {
        result.errorText = "Target stitch size must be positive.";
        return result;
    }

    const QImage scaledImage = image.convertToFormat(QImage::Format_ARGB32).scaled(
        settings.targetWidth,
        settings.targetHeight,
        Qt::IgnoreAspectRatio,
        Qt::SmoothTransformation
    );

    if (scaledImage.isNull()) {
        result.errorText = "Could not scale the selected image.";
        return result;
    }

    switch (settings.paletteMode) {
    case ImportPaletteMode::UseCurrentPalette:
        result.paletteEntries = m_projectPalette;
        if (result.paletteEntries.isEmpty()) {
            result.errorText = "The project palette must contain at least one color.";
            return result;
        }
        break;
    case ImportPaletteMode::MatchToDmcColors:
        result.paletteEntries = dmcPaletteFromImage(scaledImage, settings.maxColors);
        if (result.paletteEntries.isEmpty()) {
            result.errorText = "Could not match this image to DMC colors.";
            return result;
        }
        break;
    }

    QSet<QString> usedHexes;
    result.cells.reserve(settings.targetWidth * settings.targetHeight);
    result.previewImage = QImage(settings.targetWidth, settings.targetHeight, QImage::Format_RGB32);
    result.previewImage.fill(QColor("#f8fafc"));

    for (int y = 0; y < settings.targetHeight; ++y) {
        for (int x = 0; x < settings.targetWidth; ++x) {
            const QColor pixelColor = scaledImage.pixelColor(x, y);
            if (pixelColor.alpha() == 0) {
                result.cells.append(QColor());
                ++result.emptyCount;
                result.previewImage.setPixelColor(x, y, QColor("#f8fafc"));
                continue;
            }

            const QColor matchedColor = nearestPaletteColor(pixelColor, result.paletteEntries);
            result.cells.append(matchedColor);
            result.previewImage.setPixelColor(x, y, matchedColor.isValid() ? matchedColor : QColor("#f8fafc"));
            if (matchedColor.isValid()) {
                usedHexes.insert(normalizedHex(matchedColor.name(QColor::HexRgb)));
            }
        }
    }

    result.colorCount = usedHexes.size();
    result.isValid = true;
    return result;
}

QVector<ProjectPaletteEntry> MainWindow::dmcPaletteFromImage(const QImage &scaledImage, int maxColors) const
{
    const int colorLimit = qBound(2, maxColors, 64);
    QSet<QString> usedCodes;
    QVector<ProjectPaletteEntry> palette;
    palette.reserve(colorLimit);

    for (const ColorBucket &bucket : sortedColorBucketsFromImage(scaledImage)) {
        if (palette.size() >= colorLimit) {
            break;
        }

        const QColor representativeColor = representativeColorForBucket(bucket);
        const DmcColor dmcColor = DmcColorDatabase::nearestColor(representativeColor);
        if (dmcColor.code.isEmpty()) {
            continue;
        }

        const QString normalizedDmcCode = normalizedCode(dmcColor.code);
        if (usedCodes.contains(normalizedDmcCode)) {
            continue;
        }

        ProjectPaletteEntry entry;
        entry.code = dmcColor.code;
        entry.name = dmcColor.name;
        entry.hex = normalizedHex(dmcColor.hex);
        entry.symbol = StitchSymbols::symbolForIndex(palette.size());
        palette.append(entry);
        usedCodes.insert(normalizedDmcCode);
    }

    return palette;
}

QColor MainWindow::nearestPaletteColor(const QColor &color) const
{
    return nearestPaletteColor(color, m_projectPalette);
}

QColor MainWindow::nearestPaletteColor(const QColor &color, const QVector<ProjectPaletteEntry> &palette) const
{
    QColor bestColor;
    int bestDistance = std::numeric_limits<int>::max();

    for (const ProjectPaletteEntry &entry : palette) {
        const QColor paletteColor(entry.hex);
        if (!paletteColor.isValid()) {
            continue;
        }

        const int distance = rgbDistanceSquared(color, paletteColor);
        if (!bestColor.isValid() || distance < bestDistance) {
            bestColor = paletteColor;
            bestDistance = distance;
        }
    }

    return bestColor;
}

bool MainWindow::readPatternFile(const QString &filePath)
{
    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Open Failed", "Could not read pattern file.");
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());

    if (!document.isObject()) {
        QMessageBox::warning(this, "Open Failed", "This is not a valid pattern file.");
        return false;
    }

    const QJsonObject object = document.object();
    const QVector<ProjectPaletteEntry> loadedPalette = paletteFromJson(object);

    m_isLoadingProject = true;
    const bool loadedPattern = m_canvas->fromJson(object);
    m_isLoadingProject = false;

    if (!loadedPattern) {
        QMessageBox::warning(this, "Open Failed", "This pattern file could not be loaded.");
        return false;
    }

    m_projectPalette = loadedPalette;
    m_selectedPaletteIndex = 0;
    refreshProjectPaletteUi();
    selectPaletteEntry(0);
    clearUndoHistory();

    return true;
}
