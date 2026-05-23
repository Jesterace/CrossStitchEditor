#pragma once

#include <QDialog>

class QCheckBox;
class QLabel;
class QRadioButton;
class QSpinBox;

class ImportImageDialog : public QDialog
{
public:
    enum class PaletteMode {
        UseCurrentPalette,
        GeneratePalette
    };

    explicit ImportImageDialog(int imageWidth, int imageHeight, int maxPatternSize, QWidget *parent = nullptr);

    int targetWidth() const;
    int targetHeight() const;
    bool preserveAspectRatio() const;
    PaletteMode paletteMode() const;
    int maxColors() const;

private:
    void updateHeightFromWidth(int width);
    void updateWidthFromHeight(int height);
    void updatePaletteModeUi();

    int m_imageWidth = 1;
    int m_imageHeight = 1;
    int m_maxPatternSize = 1;
    QSpinBox *m_widthSpinBox = nullptr;
    QSpinBox *m_heightSpinBox = nullptr;
    QCheckBox *m_preserveAspectCheckBox = nullptr;
    QRadioButton *m_useCurrentPaletteRadio = nullptr;
    QRadioButton *m_generatePaletteRadio = nullptr;
    QLabel *m_maxColorsLabel = nullptr;
    QSpinBox *m_maxColorsSpinBox = nullptr;
};
