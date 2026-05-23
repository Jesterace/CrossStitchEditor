#include "MainWindow.h"
#include "StitchCanvas.h"

#include <QLabel>
#include <QScrollArea>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupUi();
}

void MainWindow::setupUi()
{
    setWindowTitle("CrossStitchEditor v0.2.00");
    resize(1000, 700);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    auto *label = new QLabel(
        "CrossStitchEditor v0.2.00 — Stitch Grid Canvas\n"
        "Left-click: place stitch    Right-click: erase",
        central
    );

    auto *canvas = new StitchCanvas(central);

    auto *scrollArea = new QScrollArea(central);
    scrollArea->setWidget(canvas);
    scrollArea->setWidgetResizable(false);

    layout->addWidget(label);
    layout->addWidget(scrollArea, 1);

    setCentralWidget(central);
    statusBar()->showMessage("Ready");
}
