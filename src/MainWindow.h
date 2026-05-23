#pragma once

#include <QMainWindow>
#include <QString>

class StitchCanvas;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    void setupUi();
    void setupMenus();

    void newPattern();
    void openPattern();
    void savePattern();
    void savePatternAs();

    bool writePatternFile(const QString &filePath);
    bool readPatternFile(const QString &filePath);

    StitchCanvas *m_canvas = nullptr;
    QString m_currentFilePath;
};
