#include "MainWindow.h"
#include "StitchCanvas.h"

#include <QAction>
#include <QActionGroup>
#include <QColor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>

namespace {
constexpr int DefaultPatternSize = 32;
constexpr int MaxPatternSize = 300;
constexpr const char *AppTitle = "CrossStitchEditor v0.6.00";
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupUi();
}

void MainWindow::setupUi()
{
    setWindowTitle(AppTitle);
    resize(1000, 700);

    setupMenus();

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    auto *label = new QLabel(AppTitle, central);

    m_canvas = new StitchCanvas(central);

    auto *toolBar = addToolBar("Tools");
    toolBar->setMovable(false);

    auto *toolGroup = new QActionGroup(toolBar);
    toolGroup->setExclusive(true);

    struct ToolAction {
        const char *name;
        StitchCanvas::Tool tool;
    };

    const ToolAction tools[] = {
        {"Pencil", StitchCanvas::Tool::Pencil},
        {"Eraser", StitchCanvas::Tool::Eraser},
        {"Fill", StitchCanvas::Tool::Fill}
    };

    for (const auto &entry : tools) {
        auto *action = toolBar->addAction(entry.name);
        action->setCheckable(true);
        action->setActionGroup(toolGroup);

        if (entry.tool == StitchCanvas::Tool::Pencil) {
            action->setChecked(true);
        }

        connect(action, &QAction::triggered, this, [this, entry]() {
            m_canvas->setCurrentTool(entry.tool);
            statusBar()->showMessage(QString("Selected tool: %1").arg(entry.name));
        });
    }

    auto *paletteLayout = new QHBoxLayout();

    struct PaletteColor {
        const char *name;
        const char *hex;
    };

    const PaletteColor colors[] = {
        {"Blue", "#3b82f6"},
        {"Red", "#ef4444"},
        {"Green", "#22c55e"},
        {"Yellow", "#eab308"},
        {"Purple", "#a855f7"},
        {"Black", "#111827"},
        {"White", "#ffffff"}
    };

    for (const auto &entry : colors) {
        auto *button = new QPushButton(entry.name, central);
        button->setMinimumHeight(34);
        button->setStyleSheet(QString(
            "QPushButton { background-color: %1; color: %2; border: 1px solid #555; padding: 6px; }"
        ).arg(entry.hex, entry.hex == QString("#ffffff") ? "#000000" : "#ffffff"));

        QColor color(entry.hex);

        QObject::connect(button, &QPushButton::clicked, this, [this, color, entry]() {
            m_canvas->setCurrentColor(color);
            statusBar()->showMessage(QString("Selected color: %1").arg(entry.name));
        });

        paletteLayout->addWidget(button);
    }

    paletteLayout->addStretch();

    auto *scrollArea = new QScrollArea(central);
    scrollArea->setWidget(m_canvas);
    scrollArea->setWidgetResizable(false);

    layout->addWidget(label);
    layout->addLayout(paletteLayout);
    layout->addWidget(scrollArea, 1);

    setCentralWidget(central);
    statusBar()->showMessage("Selected tool: Pencil | Selected color: Blue");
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
