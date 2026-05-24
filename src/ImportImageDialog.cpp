#include "ImportImageDialog.h"

#include <utility>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPixmap>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QtGlobal>

ImportImageDialog::ImportImageDialog(
    int imageWidth,
    int imageHeight,
    int maxPatternSize,
    PreviewProvider previewProvider,
    QWidget *parent
)
    : QDialog(parent)
    , m_imageWidth(qMax(1, imageWidth))
    , m_imageHeight(qMax(1, imageHeight))
    , m_maxPatternSize(qMax(1, maxPatternSize))
    , m_previewProvider(std::move(previewProvider))
{
    setWindowTitle("Import Image");

    auto *layout = new QFormLayout(this);

    auto *sourceSizeLabel = new QLabel(QString("%1 x %2 px").arg(m_imageWidth).arg(m_imageHeight), this);
    layout->addRow("Image size:", sourceSizeLabel);

    m_widthSpinBox = new QSpinBox(this);
    m_widthSpinBox->setRange(1, m_maxPatternSize);

    m_heightSpinBox = new QSpinBox(this);
    m_heightSpinBox->setRange(1, m_maxPatternSize);

    const double scale = qMin(
        1.0,
        qMin(
            static_cast<double>(m_maxPatternSize) / static_cast<double>(m_imageWidth),
            static_cast<double>(m_maxPatternSize) / static_cast<double>(m_imageHeight)
        )
    );
    const int initialWidth = qBound(1, qRound(static_cast<double>(m_imageWidth) * scale), m_maxPatternSize);
    const int initialHeight = qBound(1, qRound(static_cast<double>(m_imageHeight) * scale), m_maxPatternSize);

    m_widthSpinBox->setValue(initialWidth);
    m_heightSpinBox->setValue(initialHeight);

    layout->addRow("Target &width:", m_widthSpinBox);
    layout->addRow("Target &height:", m_heightSpinBox);

    m_preserveAspectCheckBox = new QCheckBox("Preserve aspect ratio", this);
    m_preserveAspectCheckBox->setChecked(true);
    layout->addRow(QString(), m_preserveAspectCheckBox);

    m_useCurrentPaletteRadio = new QRadioButton("Use current project palette", this);
    m_useCurrentPaletteRadio->setChecked(true);
    m_generatePaletteRadio = new QRadioButton("Generate image palette", this);
    m_matchDmcRadio = new QRadioButton("Match to DMC colors", this);
    layout->addRow("Palette:", m_useCurrentPaletteRadio);
    layout->addRow(QString(), m_generatePaletteRadio);
    layout->addRow(QString(), m_matchDmcRadio);

    m_maxColorsLabel = new QLabel("Max colors:", this);
    m_maxColorsSpinBox = new QSpinBox(this);
    m_maxColorsSpinBox->setRange(2, 64);
    m_maxColorsSpinBox->setValue(16);
    layout->addRow(m_maxColorsLabel, m_maxColorsSpinBox);

    connect(m_widthSpinBox, &QSpinBox::valueChanged, this, &ImportImageDialog::updateHeightFromWidth);
    connect(m_heightSpinBox, &QSpinBox::valueChanged, this, &ImportImageDialog::updateWidthFromHeight);
    connect(m_preserveAspectCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (checked) {
            updateHeightFromWidth(m_widthSpinBox->value());
        } else {
            updatePreview();
        }
    });
    connect(m_useCurrentPaletteRadio, &QRadioButton::toggled, this, [this]() {
        updatePaletteModeUi();
    });
    connect(m_generatePaletteRadio, &QRadioButton::toggled, this, [this]() {
        updatePaletteModeUi();
    });
    connect(m_matchDmcRadio, &QRadioButton::toggled, this, [this]() {
        updatePaletteModeUi();
    });
    connect(m_maxColorsSpinBox, &QSpinBox::valueChanged, this, [this]() {
        updatePreview();
    });

    m_previewLabel = new QLabel(this);
    m_previewLabel->setAlignment(Qt::AlignCenter);
    m_previewLabel->setFixedSize(220, 220);
    m_previewLabel->setFrameShape(QFrame::StyledPanel);
    m_previewLabel->setStyleSheet("QLabel { background: #f8fafc; color: #4b5563; }");
    layout->addRow("Preview:", m_previewLabel);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setWordWrap(true);
    m_summaryLabel->setStyleSheet("QLabel { color: #374151; }");
    layout->addRow(QString(), m_summaryLabel);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addRow(buttons);

    updatePaletteModeUi();
}

int ImportImageDialog::targetWidth() const
{
    return m_widthSpinBox->value();
}

int ImportImageDialog::targetHeight() const
{
    return m_heightSpinBox->value();
}

bool ImportImageDialog::preserveAspectRatio() const
{
    return m_preserveAspectCheckBox->isChecked();
}

ImportPaletteMode ImportImageDialog::paletteMode() const
{
    if (m_generatePaletteRadio->isChecked()) {
        return ImportPaletteMode::GenerateImagePalette;
    }

    if (m_matchDmcRadio->isChecked()) {
        return ImportPaletteMode::MatchToDmcColors;
    }

    return ImportPaletteMode::UseCurrentPalette;
}

int ImportImageDialog::maxColors() const
{
    return m_maxColorsSpinBox->value();
}

ImportImageSettings ImportImageDialog::settings() const
{
    return {
        targetWidth(),
        targetHeight(),
        preserveAspectRatio(),
        paletteMode(),
        maxColors()
    };
}

void ImportImageDialog::updateHeightFromWidth(int width)
{
    if (!m_preserveAspectCheckBox->isChecked()) {
        updatePreview();
        return;
    }

    const QSignalBlocker blocker(m_heightSpinBox);
    const int height = qBound(
        1,
        qRound(static_cast<double>(width) * static_cast<double>(m_imageHeight) / static_cast<double>(m_imageWidth)),
        m_maxPatternSize
    );
    m_heightSpinBox->setValue(height);
    updatePreview();
}

void ImportImageDialog::updateWidthFromHeight(int height)
{
    if (!m_preserveAspectCheckBox->isChecked()) {
        updatePreview();
        return;
    }

    const QSignalBlocker blocker(m_widthSpinBox);
    const int width = qBound(
        1,
        qRound(static_cast<double>(height) * static_cast<double>(m_imageWidth) / static_cast<double>(m_imageHeight)),
        m_maxPatternSize
    );
    m_widthSpinBox->setValue(width);
    updatePreview();
}

void ImportImageDialog::updatePaletteModeUi()
{
    const bool usesMaxColors = paletteMode() != ImportPaletteMode::UseCurrentPalette;
    m_maxColorsLabel->setVisible(usesMaxColors);
    m_maxColorsSpinBox->setVisible(usesMaxColors);
    updatePreview();
    adjustSize();
}

void ImportImageDialog::updatePreview()
{
    if (m_previewLabel == nullptr || m_summaryLabel == nullptr || !m_previewProvider) {
        return;
    }

    const ImportPreviewData preview = m_previewProvider(settings());
    if (!preview.isValid) {
        m_previewLabel->setText("No preview");
        m_previewLabel->setPixmap(QPixmap());
        m_summaryLabel->setText(preview.errorText);
        return;
    }

    m_previewLabel->setText(QString());
    m_previewLabel->setPixmap(QPixmap::fromImage(preview.previewImage).scaled(
        m_previewLabel->size(),
        Qt::KeepAspectRatio,
        Qt::SmoothTransformation
    ));
    m_summaryLabel->setText(preview.summaryText);
}
