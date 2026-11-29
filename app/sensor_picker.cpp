// SPDX-License-Identifier: GPL-3.0-or-later
#include "sensor_picker.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

SensorPicker::SensorPicker(const QList<SensorInfo> &catalogue, bool hasSelection, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Pick a sensor"));
    resize(560, 520);
    auto *layout = new QVBoxLayout(this);

    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Filter by name, group or key"));
    layout->addWidget(m_search);

    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({tr("Sensor"), tr("Key"), tr("Unit")});
    m_tree->setRootIsDecorated(true);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);

    QMap<QString, QTreeWidgetItem *> groups;
    for (const SensorInfo &info : catalogue) {
        QTreeWidgetItem *&group = groups[info.group];
        if (!group) {
            group = new QTreeWidgetItem(m_tree, {info.group});
            group->setFirstColumnSpanned(true);
        }
        auto *item = new QTreeWidgetItem(group, {info.name, info.key, info.unit});
        item->setData(0, Qt::UserRole, info.key);
    }
    layout->addWidget(m_tree, 1);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        if (item->data(0, Qt::UserRole).isValid())
            accept(!m_hasSelection);  // a double-click uses the selected item, or adds one when none is selected
    });
    connect(m_search, &QLineEdit::textChanged, this, &SensorPicker::filter);

    auto *row = new QHBoxLayout;
    m_kind = new QComboBox;
    m_kind->addItem(tr("Text"), static_cast<int>(ItemKind::Text));
    m_kind->addItem(tr("Bar"), static_cast<int>(ItemKind::Bar));
    m_kind->addItem(tr("Gauge"), static_cast<int>(ItemKind::Gauge));
    m_kind->addItem(tr("Graph"), static_cast<int>(ItemKind::Graph));
    row->addWidget(new QLabel(tr("New item:")));
    row->addWidget(m_kind);
    row->addStretch(1);
    m_useSelected = new QPushButton(tr("Use for selected item"));
    m_useSelected->setEnabled(hasSelection);
    m_useSelected->setDefault(hasSelection);  // Enter uses the selected item when there is one
    m_addNew = new QPushButton(tr("Add as new item"));
    m_addNew->setDefault(!hasSelection);
    m_hasSelection = hasSelection;
    row->addWidget(m_useSelected);
    row->addWidget(m_addNew);
    layout->addLayout(row);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_useSelected, &QPushButton::clicked, this, [this] { accept(false); });
    connect(m_addNew, &QPushButton::clicked, this, [this] { accept(true); });
}

void SensorPicker::filter(const QString &text)
{
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        int shown = 0;
        for (int c = 0; c < group->childCount(); ++c) {
            QTreeWidgetItem *child = group->child(c);
            const bool match = text.isEmpty() || group->text(0).contains(text, Qt::CaseInsensitive)
                               || child->text(0).contains(text, Qt::CaseInsensitive)
                               || child->text(1).contains(text, Qt::CaseInsensitive);
            child->setHidden(!match);
            shown += match;
        }
        group->setHidden(shown == 0);
        group->setExpanded(!text.isEmpty() || shown > 0);
    }
}

void SensorPicker::accept(bool addNew)
{
    if (key().isEmpty())
        return;
    m_addNew_ = addNew;
    QDialog::accept();
}

QString SensorPicker::key() const
{
    const QList<QTreeWidgetItem *> selected = m_tree->selectedItems();
    for (QTreeWidgetItem *item : selected) {
        if (item->data(0, Qt::UserRole).isValid())
            return item->data(0, Qt::UserRole).toString();
    }
    return {};
}

ItemKind SensorPicker::kind() const
{
    return static_cast<ItemKind>(m_kind->currentData().toInt());
}
