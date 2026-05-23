#pragma once

#include <QDialog>
#include <QString>
#include <QVector>

class QLineEdit;
class QPushButton;
class QTableWidget;

struct DmcColor {
    QString code;
    QString name;
    QString hex;
};

class AddColorDialog : public QDialog
{
public:
    explicit AddColorDialog(QWidget *parent = nullptr);

    DmcColor selectedColor() const;

private:
    void filterColors();
    void updateAddButton();
    void acceptSelection();

    QLineEdit *m_searchEdit = nullptr;
    QTableWidget *m_colorTable = nullptr;
    QPushButton *m_addButton = nullptr;
    QVector<DmcColor> m_filteredColors;
    DmcColor m_selectedColor;
};
