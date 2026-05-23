#pragma once

#include <QDialog>

class QCheckBox;
class QSpinBox;

class ImportImageDialog : public QDialog
{
public:
    explicit ImportImageDialog(int imageWidth, int imageHeight, int maxPatternSize, QWidget *parent = nullptr);

    int targetWidth() const;
    int targetHeight() const;

private:
    void updateHeightFromWidth(int width);
    void updateWidthFromHeight(int height);

    int m_imageWidth = 1;
    int m_imageHeight = 1;
    int m_maxPatternSize = 1;
    QSpinBox *m_widthSpinBox = nullptr;
    QSpinBox *m_heightSpinBox = nullptr;
    QCheckBox *m_preserveAspectCheckBox = nullptr;
};
