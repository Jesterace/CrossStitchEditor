#pragma once

#include <functional>

#include <QDialog>
#include <QImage>
#include <QString>

class QCheckBox;
class QLabel;
class QRadioButton;
class QSpinBox;

enum class ImportPaletteMode {
    UseCurrentPalette,
    GenerateImagePalette,
    MatchToDmcColors
};

struct ImportImageSettings {
    int targetWidth = 1;
    int targetHeight = 1;
    bool preserveAspectRatio = true;
    ImportPaletteMode paletteMode = ImportPaletteMode::UseCurrentPalette;
    int maxColors = 16;
};

struct ImportPreviewData {
    bool isValid = false;
    QImage previewImage;
    QString summaryText;
    QString errorText;
};

class ImportImageDialog : public QDialog
{
public:
    using PreviewProvider = std::function<ImportPreviewData(const ImportImageSettings &)>;

    explicit ImportImageDialog(
        int imageWidth,
        int imageHeight,
        int maxPatternSize,
        PreviewProvider previewProvider,
        QWidget *parent = nullptr
    );

    int targetWidth() const;
    int targetHeight() const;
    bool preserveAspectRatio() const;
    ImportPaletteMode paletteMode() const;
    int maxColors() const;
    ImportImageSettings settings() const;

private:
    void updateHeightFromWidth(int width);
    void updateWidthFromHeight(int height);
    void updatePaletteModeUi();
    void updatePreview();

    int m_imageWidth = 1;
    int m_imageHeight = 1;
    int m_maxPatternSize = 1;
    PreviewProvider m_previewProvider;
    QSpinBox *m_widthSpinBox = nullptr;
    QSpinBox *m_heightSpinBox = nullptr;
    QCheckBox *m_preserveAspectCheckBox = nullptr;
    QRadioButton *m_useCurrentPaletteRadio = nullptr;
    QRadioButton *m_generatePaletteRadio = nullptr;
    QRadioButton *m_matchDmcRadio = nullptr;
    QLabel *m_maxColorsLabel = nullptr;
    QSpinBox *m_maxColorsSpinBox = nullptr;
    QLabel *m_previewLabel = nullptr;
    QLabel *m_summaryLabel = nullptr;
};
