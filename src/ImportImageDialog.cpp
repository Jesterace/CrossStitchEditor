#include "ImportImageDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QtGlobal>

ImportImageDialog::ImportImageDialog(int imageWidth, int imageHeight, int maxPatternSize, QWidget *parent)
    : QDialog(parent)
    , m_imageWidth(qMax(1, imageWidth))
    , m_imageHeight(qMax(1, imageHeight))
    , m_maxPatternSize(qMax(1, maxPatternSize))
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

    connect(m_widthSpinBox, &QSpinBox::valueChanged, this, &ImportImageDialog::updateHeightFromWidth);
    connect(m_heightSpinBox, &QSpinBox::valueChanged, this, &ImportImageDialog::updateWidthFromHeight);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addRow(buttons);
}

int ImportImageDialog::targetWidth() const
{
    return m_widthSpinBox->value();
}

int ImportImageDialog::targetHeight() const
{
    return m_heightSpinBox->value();
}

void ImportImageDialog::updateHeightFromWidth(int width)
{
    if (!m_preserveAspectCheckBox->isChecked()) {
        return;
    }

    const QSignalBlocker blocker(m_heightSpinBox);
    const int height = qBound(
        1,
        qRound(static_cast<double>(width) * static_cast<double>(m_imageHeight) / static_cast<double>(m_imageWidth)),
        m_maxPatternSize
    );
    m_heightSpinBox->setValue(height);
}

void ImportImageDialog::updateWidthFromHeight(int height)
{
    if (!m_preserveAspectCheckBox->isChecked()) {
        return;
    }

    const QSignalBlocker blocker(m_widthSpinBox);
    const int width = qBound(
        1,
        qRound(static_cast<double>(height) * static_cast<double>(m_imageWidth) / static_cast<double>(m_imageHeight)),
        m_maxPatternSize
    );
    m_widthSpinBox->setValue(width);
}
