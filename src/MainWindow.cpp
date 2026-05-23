#include "MainWindow.h"
#include "StitchCanvas.h"

#include <QColor>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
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
    setWindowTitle("CrossStitchEditor v0.3.00");
    resize(1000, 700);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    auto *label = new QLabel(
        "CrossStitchEditor v0.3.00 — Basic Color Palette\n"
        "Choose a color, left-click to place stitch, right-click to erase.",
        central
    );

    auto *canvas = new StitchCanvas(central);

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

        QObject::connect(button, &QPushButton::clicked, this, [canvas, color, entry, this]() {
            canvas->setCurrentColor(color);
            statusBar()->showMessage(QString("Selected color: %1").arg(entry.name));
        });

        paletteLayout->addWidget(button);
    }

    paletteLayout->addStretch();

    auto *scrollArea = new QScrollArea(central);
    scrollArea->setWidget(canvas);
    scrollArea->setWidgetResizable(false);

    layout->addWidget(label);
    layout->addLayout(paletteLayout);
    layout->addWidget(scrollArea, 1);

    setCentralWidget(central);
    statusBar()->showMessage("Selected color: Blue");
}
