#include "MainWindow.h"

#include <QFrame>
#include <QLabel>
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
    setWindowTitle("CrossStitchEditor v0.1.00");
    resize(1000, 700);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(40, 40, 40, 40);

    auto *panel = new QFrame(central);
    panel->setFrameShape(QFrame::StyledPanel);
    panel->setStyleSheet(
        "QFrame { background: #2b2b2b; border: 2px solid #666; border-radius: 8px; }"
        "QLabel { color: white; font-size: 24px; }"
    );

    auto *panelLayout = new QVBoxLayout(panel);

    auto *label = new QLabel(
        "CrossStitchEditor v0.1.00\n\n"
        "First build is alive.\n\n"
        "Next: create the stitch grid canvas.",
        panel
    );

    label->setAlignment(Qt::AlignCenter);
    panelLayout->addWidget(label);

    layout->addWidget(panel);
    setCentralWidget(central);

    statusBar()->showMessage("Ready");
}
