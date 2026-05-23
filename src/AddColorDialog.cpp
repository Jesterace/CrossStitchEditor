#include "AddColorDialog.h"

#include <QAbstractItemView>
#include <QColor>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace {
const QVector<DmcColor> &dmcSampleLibrary()
{
    static const QVector<DmcColor> colors = {
        {"310", "Black", "#000000"},
        {"321", "Red", "#C72B3B"},
        {"666", "Bright Red", "#E31D42"},
        {"699", "Green", "#056517"},
        {"700", "Bright Green", "#07731B"},
        {"702", "Kelly Green", "#47A72F"},
        {"742", "Tangerine", "#FFBF57"},
        {"743", "Yellow Medium", "#FFE692"},
        {"745", "Light Pale Yellow", "#FFE9AD"},
        {"797", "Royal Blue", "#13477D"},
        {"820", "Very Dark Royal Blue", "#0E365C"},
        {"898", "Very Dark Coffee Brown", "#492A13"},
        {"900", "Dark Burnt Orange", "#D15807"},
        {"904", "Very Dark Parrot Green", "#557822"},
        {"939", "Very Dark Navy Blue", "#1B2853"},
        {"973", "Bright Canary", "#FFC515"},
        {"995", "Electric Blue", "#2696B6"},
        {"996", "Electric Blue Medium", "#30C2EC"},
        {"3078", "Very Light Golden Yellow", "#FDF9CD"},
        {"B5200", "Snow White", "#FFFFFF"},
        {"Blanc", "White", "#FCFBF8"},
        {"Ecru", "Ecru", "#CDBCA3"}
    };

    return colors;
}
}

AddColorDialog::AddColorDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Add Color");
    resize(520, 440);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Search DMC code or color name");
    layout->addWidget(m_searchEdit);

    m_colorTable = new QTableWidget(this);
    m_colorTable->setColumnCount(4);
    m_colorTable->setHorizontalHeaderLabels({"Swatch", "DMC", "Color Name", "Hex"});
    m_colorTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_colorTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_colorTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_colorTable->setShowGrid(false);
    m_colorTable->verticalHeader()->hide();
    m_colorTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_colorTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_colorTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_colorTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    layout->addWidget(m_colorTable, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_addButton = buttons->button(QDialogButtonBox::Ok);
    m_addButton->setText("Add");
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        acceptSelection();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_searchEdit, &QLineEdit::textChanged, this, [this]() {
        filterColors();
    });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this]() {
        acceptSelection();
    });
    connect(m_colorTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        acceptSelection();
    });
    connect(m_colorTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        updateAddButton();
    });

    filterColors();
}

DmcColor AddColorDialog::selectedColor() const
{
    return m_selectedColor;
}

void AddColorDialog::filterColors()
{
    const QString searchText = m_searchEdit->text().trimmed();
    m_filteredColors.clear();

    for (const DmcColor &color : dmcSampleLibrary()) {
        const QString dmcCode = QString("DMC %1").arg(color.code);
        if (searchText.isEmpty()
            || color.code.contains(searchText, Qt::CaseInsensitive)
            || dmcCode.contains(searchText, Qt::CaseInsensitive)
            || color.name.contains(searchText, Qt::CaseInsensitive)) {
            m_filteredColors.append(color);
        }
    }

    m_colorTable->setRowCount(m_filteredColors.size());

    for (int row = 0; row < m_filteredColors.size(); ++row) {
        const DmcColor &color = m_filteredColors[row];

        auto *swatchItem = new QTableWidgetItem;
        swatchItem->setBackground(QColor(color.hex));
        swatchItem->setToolTip(color.hex);
        swatchItem->setTextAlignment(Qt::AlignCenter);
        m_colorTable->setItem(row, 0, swatchItem);

        auto *codeItem = new QTableWidgetItem(QString("DMC %1").arg(color.code));
        codeItem->setData(Qt::UserRole, row);
        m_colorTable->setItem(row, 1, codeItem);

        auto *nameItem = new QTableWidgetItem(color.name);
        m_colorTable->setItem(row, 2, nameItem);

        auto *hexItem = new QTableWidgetItem(color.hex);
        m_colorTable->setItem(row, 3, hexItem);

        m_colorTable->setRowHeight(row, 26);
    }

    if (!m_filteredColors.isEmpty()) {
        m_colorTable->selectRow(0);
    }

    updateAddButton();
}

void AddColorDialog::updateAddButton()
{
    m_addButton->setEnabled(m_colorTable->currentRow() >= 0 && m_colorTable->currentRow() < m_filteredColors.size());
}

void AddColorDialog::acceptSelection()
{
    const int row = m_colorTable->currentRow();
    if (row < 0 || row >= m_filteredColors.size()) {
        return;
    }

    m_selectedColor = m_filteredColors[row];
    accept();
}
