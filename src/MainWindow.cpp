#include "MainWindow.h"
#include "StitchCanvas.h"

#include <QAbstractItemView>
#include <QAction>
#include <QButtonGroup>
#include <QColor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QJsonDocument>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSize>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace {
constexpr int DefaultPatternSize = 32;
constexpr int MaxPatternSize = 300;
constexpr const char *AppTitle = "CrossStitchEditor v0.8.00";

struct PaletteEntry {
    const char *code;
    const char *name;
    const char *hex;
    const char *symbol;
};

constexpr PaletteEntry PaletteEntries[] = {
    {"995", "Electric Blue", "#2696B6", "●"},
    {"666", "Bright Red", "#E31D42", "■"},
    {"699", "Green", "#056517", "▲"},
    {"973", "Bright Canary", "#FFC515", "★"},
    {"550", "Violet", "#5C184E", "♣"},
    {"310", "Black", "#000000", "◆"},
    {"B5200", "Snow White", "#FFFFFF", "○"}
};
constexpr int PaletteEntryCount = sizeof(PaletteEntries) / sizeof(PaletteEntries[0]);

struct ColorSymbolAlias {
    const char *hex;
    const char *symbol;
};

constexpr ColorSymbolAlias LegacyColorSymbolAliases[] = {
    {"#3b82f6", "●"},
    {"#ef4444", "■"},
    {"#22c55e", "▲"},
    {"#eab308", "★"},
    {"#a855f7", "♣"},
    {"#111827", "◆"}
};

QString chartTextColor(const QColor &color)
{
    const int brightness = (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    return brightness > 130 ? "#111827" : "#ffffff";
}

QString dmcColorText(const PaletteEntry &entry)
{
    return QString("DMC %1 %2").arg(entry.code, entry.name);
}

QString dmcCodeText(const PaletteEntry &entry)
{
    return QString("DMC %1").arg(entry.code);
}

QString paletteSwatchStyle(const PaletteEntry &entry, bool selected)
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

QString selectedPreviewStyle(const PaletteEntry &entry)
{
    const QColor color(entry.hex);

    return QString(
        "QLabel {"
        " background-color: %1;"
        " color: %2;"
        " border: 1px solid #4b5563;"
        " border-radius: 4px;"
        " font-size: 18px;"
        " font-weight: 700;"
        "}"
    ).arg(entry.hex, chartTextColor(color));
}

QString legendSwatchStyle(const PaletteEntry &entry)
{
    return QString(
        "QLabel { background-color: %1; border: 1px solid #6b7280; border-radius: 2px; }"
    ).arg(entry.hex);
}

void addColorSymbol(QHash<QString, QString> &colorSymbols, const char *hex, const char *symbol)
{
    if (QString(symbol).isEmpty()) {
        return;
    }

    colorSymbols.insert(QColor(hex).name(QColor::HexRgb).toLower(), symbol);
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupUi();
}

void MainWindow::setupUi()
{
    setWindowTitle(AppTitle);
    resize(1180, 760);

    setupMenus();

    auto *central = new QWidget(this);
    auto *layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_canvas = new StitchCanvas(central);

    QHash<QString, QString> colorSymbols;
    for (const auto &entry : PaletteEntries) {
        addColorSymbol(colorSymbols, entry.hex, entry.symbol);
    }
    for (const auto &alias : LegacyColorSymbolAliases) {
        addColorSymbol(colorSymbols, alias.hex, alias.symbol);
    }
    m_canvas->setColorSymbols(colorSymbols);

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
        {"Fill", ":/resources/icons/fill.svg", StitchCanvas::Tool::Fill}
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

        connect(button, &QToolButton::clicked, this, [this, entry]() {
            m_canvas->setCurrentTool(entry.tool);
            m_selectedToolName = entry.name;
            updateSelectionStatus();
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

    constexpr int SwatchColumns = 5;
    for (int index = 0; index < PaletteEntryCount; ++index) {
        const PaletteEntry &entry = PaletteEntries[index];
        auto *button = new QPushButton(entry.symbol, swatchContainer);
        button->setFixedSize(34, 34);
        button->setToolTip(QString("%1 - %2").arg(dmcCodeText(entry), entry.name));
        button->setStyleSheet(paletteSwatchStyle(entry, index == m_selectedPaletteIndex));

        connect(button, &QPushButton::clicked, this, [this, index]() {
            selectPaletteEntry(index);
        });

        m_colorSwatches.append(button);
        swatchGrid->addWidget(button, index / SwatchColumns, index % SwatchColumns);
    }

    swatchGrid->setColumnStretch(SwatchColumns, 1);
    swatchScrollArea->setWidget(swatchContainer);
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
    selectedColorLayout->setColumnStretch(2, 1);
    rightLayout->addWidget(selectedColorGroup);

    auto *legendGroup = new QGroupBox("Legend", rightPanel);
    auto *legendLayout = new QVBoxLayout(legendGroup);
    legendLayout->setContentsMargins(10, 12, 10, 10);

    auto *legendTable = new QTableWidget(PaletteEntryCount, 4, legendGroup);
    legendTable->setHorizontalHeaderLabels({"Symbol", "Swatch", "DMC", "Color Name"});
    legendTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    legendTable->setSelectionMode(QAbstractItemView::NoSelection);
    legendTable->setFocusPolicy(Qt::NoFocus);
    legendTable->setAlternatingRowColors(true);
    legendTable->setShowGrid(false);
    legendTable->verticalHeader()->hide();
    legendTable->horizontalHeader()->setStretchLastSection(true);
    legendTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    legendTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    legendTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    legendTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);

    for (int row = 0; row < PaletteEntryCount; ++row) {
        const PaletteEntry &entry = PaletteEntries[row];

        auto *symbolItem = new QTableWidgetItem(entry.symbol);
        symbolItem->setTextAlignment(Qt::AlignCenter);
        QFont symbolFont = symbolItem->font();
        symbolFont.setBold(true);
        symbolItem->setFont(symbolFont);
        legendTable->setItem(row, 0, symbolItem);

        auto *swatchCell = new QWidget(legendTable);
        auto *swatchCellLayout = new QHBoxLayout(swatchCell);
        swatchCellLayout->setContentsMargins(0, 0, 0, 0);
        auto *swatch = new QLabel(swatchCell);
        swatch->setFixedSize(22, 18);
        swatch->setStyleSheet(legendSwatchStyle(entry));
        swatchCellLayout->addWidget(swatch, 0, Qt::AlignCenter);
        legendTable->setCellWidget(row, 1, swatchCell);

        auto *codeItem = new QTableWidgetItem(dmcCodeText(entry));
        legendTable->setItem(row, 2, codeItem);

        auto *nameItem = new QTableWidgetItem(entry.name);
        legendTable->setItem(row, 3, nameItem);
        legendTable->setRowHeight(row, 28);
    }

    legendLayout->addWidget(legendTable);
    rightLayout->addWidget(legendGroup, 1);

    layout->addWidget(toolPanel);
    layout->addWidget(scrollArea, 1);
    layout->addWidget(rightPanel);
    setCentralWidget(central);
    selectPaletteEntry(0);
}

void MainWindow::selectPaletteEntry(int index)
{
    if (index < 0 || index >= PaletteEntryCount) {
        return;
    }

    m_selectedPaletteIndex = index;
    const PaletteEntry &entry = PaletteEntries[m_selectedPaletteIndex];
    m_canvas->setCurrentColor(QColor(entry.hex));
    m_selectedColorText = dmcColorText(entry);
    updatePaletteSelection();
    updateSelectionStatus();
}

void MainWindow::updatePaletteSelection()
{
    for (int index = 0; index < m_colorSwatches.size() && index < PaletteEntryCount; ++index) {
        m_colorSwatches[index]->setStyleSheet(paletteSwatchStyle(PaletteEntries[index], index == m_selectedPaletteIndex));
    }

    const PaletteEntry &entry = PaletteEntries[m_selectedPaletteIndex];
    const QString toolTip = QString("%1 - %2").arg(dmcCodeText(entry), entry.name);

    if (m_selectedPreview != nullptr) {
        m_selectedPreview->setText(entry.symbol);
        m_selectedPreview->setToolTip(toolTip);
        m_selectedPreview->setStyleSheet(selectedPreviewStyle(entry));
    }

    if (m_selectedCodeValue != nullptr) {
        m_selectedCodeValue->setText(dmcCodeText(entry));
    }

    if (m_selectedNameValue != nullptr) {
        m_selectedNameValue->setText(entry.name);
    }

    if (m_selectedSymbolValue != nullptr) {
        m_selectedSymbolValue->setText(entry.symbol);
    }
}

void MainWindow::updateSelectionStatus()
{
    statusBar()->showMessage(QString("Selected: %1 | Tool: %2").arg(m_selectedColorText, m_selectedToolName));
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

    fileMenu->addSeparator();

    auto *saveAction = fileMenu->addAction("&Save");
    saveAction->setShortcut(QKeySequence::Save);
    connect(saveAction, &QAction::triggered, this, &MainWindow::savePattern);

    auto *saveAsAction = fileMenu->addAction("Save &As...");
    saveAsAction->setShortcut(QKeySequence::SaveAs);
    connect(saveAsAction, &QAction::triggered, this, &MainWindow::savePatternAs);

    fileMenu->addSeparator();

    auto *quitAction = fileMenu->addAction("&Quit");
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);
}

void MainWindow::newPattern()
{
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
    m_currentFilePath.clear();
    setWindowTitle(AppTitle);
    statusBar()->showMessage(
        QString("New %1 x %2 pattern").arg(widthSpinBox->value()).arg(heightSpinBox->value())
    );
}

void MainWindow::openPattern()
{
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
        setWindowTitle(QString("%1 - %2").arg(AppTitle, filePath));
        statusBar()->showMessage("Pattern opened");
    }
}

void MainWindow::savePattern()
{
    if (m_currentFilePath.isEmpty()) {
        savePatternAs();
        return;
    }

    if (writePatternFile(m_currentFilePath)) {
        statusBar()->showMessage("Pattern saved");
    }
}

void MainWindow::savePatternAs()
{
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        "Save Pattern",
        QString(),
        "Cross Stitch Pattern (*.json)"
    );

    if (filePath.isEmpty()) {
        return;
    }

    QString finalPath = filePath;
    if (!finalPath.endsWith(".json", Qt::CaseInsensitive)) {
        finalPath += ".json";
    }

    if (writePatternFile(finalPath)) {
        m_currentFilePath = finalPath;
        setWindowTitle(QString("%1 - %2").arg(AppTitle, finalPath));
        statusBar()->showMessage("Pattern saved");
    }
}

bool MainWindow::writePatternFile(const QString &filePath)
{
    QFile file(filePath);

    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, "Save Failed", "Could not write pattern file.");
        return false;
    }

    const QJsonDocument document(m_canvas->toJson());
    file.write(document.toJson(QJsonDocument::Indented));
    return true;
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

    if (!m_canvas->fromJson(document.object())) {
        QMessageBox::warning(this, "Open Failed", "This pattern file could not be loaded.");
        return false;
    }

    return true;
}
