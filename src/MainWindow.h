#pragma once

#include <QMainWindow>
#include <QString>
#include <QVector>

class QLabel;
class QPushButton;
class StitchCanvas;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    void setupUi();
    void setupMenus();
    void selectPaletteEntry(int index);
    void updatePaletteSelection();
    void updateSelectionStatus();

    void newPattern();
    void openPattern();
    void savePattern();
    void savePatternAs();

    bool writePatternFile(const QString &filePath);
    bool readPatternFile(const QString &filePath);

    StitchCanvas *m_canvas = nullptr;
    QVector<QPushButton *> m_colorSwatches;
    QLabel *m_selectedPreview = nullptr;
    QLabel *m_selectedCodeValue = nullptr;
    QLabel *m_selectedNameValue = nullptr;
    QLabel *m_selectedSymbolValue = nullptr;
    QString m_currentFilePath;
    QString m_selectedColorText;
    QString m_selectedToolName = "Pencil";
    int m_selectedPaletteIndex = 0;
};
