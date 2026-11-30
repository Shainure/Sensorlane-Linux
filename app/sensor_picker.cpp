// SPDX-License-Identifier: GPL-3.0-or-later
#include "sensor_picker.h"

#include "app_controller.h"

#include <cmath>

#include "app_controller.h"

#include <QComboBox>
#include <QInputDialog>
#include <QMenu>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

SensorPicker::SensorPicker(AppController *app, const QList<SensorInfo> &catalogue, bool hasSelection, QWidget *parent)
    : QDialog(parent), m_app(app)
{
    setWindowTitle(tr("Pick a sensor"));
    resize(560, 520);
    auto *layout = new QVBoxLayout(this);

    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Filter by name, device or key"));
    layout->addWidget(m_search);

    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({tr("Sensor"), tr("Now")});
    m_tree->setRootIsDecorated(true);
    // Right-click a sensor to give it a name of your own (kept for this machine; the key is unchanged).
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &at) {
        QTreeWidgetItem *item = m_tree->itemAt(at);
        if (!item || !item->data(0, Qt::UserRole).isValid() || !m_app)
            return;
        QMenu menu;
        QAction *rename = menu.addAction(tr("Rename…"));
        QAction *reset = menu.addAction(tr("Use the sensor's own name"));
        QAction *picked = menu.exec(m_tree->viewport()->mapToGlobal(at));
        const QString key = item->data(0, Qt::UserRole).toString();
        if (picked == rename) {
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Rename sensor"),
                                                       tr("A name for %1 (empty: the sensor's own):").arg(key),
                                                       QLineEdit::Normal, item->text(0), &ok);
            if (!ok)
                return;
            m_app->renameSensor(key, name);
        } else if (picked == reset) {
            m_app->renameSensor(key, QString());
        } else {
            return;
        }
        item->setText(0, m_app->feed().hub().info(key).name);
    });
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    QMap<QString, QTreeWidgetItem *> groups;
    for (const SensorInfo &info : catalogue) {
        QTreeWidgetItem *&group = groups[info.group];
        if (!group) {
            group = new QTreeWidgetItem(m_tree, {info.group});
            group->setFirstColumnSpanned(true);
        }
        auto *item = new QTreeWidgetItem(group, {info.name, QString()});
        item->setData(0, Qt::UserRole, info.key);
        item->setData(0, Qt::UserRole + 1, info.unit);
        item->setToolTip(0, info.key);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    layout->addWidget(m_tree, 1);

    // The key of the selected sensor: a reference for people who need it, not the name.
    m_detail = new QLabel;
    m_detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_detail);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { showDetail(); });

    // Values: the app reads the sensors the picker lists while it is open (one read for everyone), and
    // the picker shows them each time the app's tick runs.
    if (m_app) {
        QSet<QString> keys;
        for (const SensorInfo &info : catalogue)
            keys.insert(info.key);
        m_app->feed().watch(this, keys);
        connect(m_app, &AppController::frameReady, this, [this] { refreshValues(); });
        refreshValues();
    }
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

SensorPicker::~SensorPicker()
{
    if (m_app)
        m_app->feed().unwatch(this);
}

void SensorPicker::refreshValues()
{
    if (!m_app)
        return;
    SensorHub &hub = m_app->feed().hub();
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        for (int c = 0; c < group->childCount(); ++c) {
            QTreeWidgetItem *child = group->child(c);
            const Reading r = hub.reading(child->data(0, Qt::UserRole).toString());
            QString text = QStringLiteral("--");
            if (r.ok() && !r.text.isEmpty()) {
                text = r.text;
            } else if (r.ok() && !std::isnan(r.number)) {
                const double v = r.number;
                text = QString::number(v, 'f', std::abs(v) < 10 ? 1 : 0);
                const QString unit = child->data(0, Qt::UserRole + 1).toString();
                if (!unit.isEmpty())
                    text += QLatin1Char(' ') + unit;
            }
            if (child->text(1) != text)  // only rows that changed are redrawn
                child->setText(1, text);
        }
    }
}

void SensorPicker::showDetail()
{
    QTreeWidgetItem *item = m_tree->currentItem();
    const QString key = item ? item->data(0, Qt::UserRole).toString() : QString();
    m_detail->setText(key.isEmpty() ? QString() : tr("Key: %1").arg(key));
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
                               || child->data(0, Qt::UserRole).toString().contains(text, Qt::CaseInsensitive);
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

void SensorPicker::selectKey(const QString &key)
{
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        for (int c = 0; c < group->childCount(); ++c) {
            QTreeWidgetItem *child = group->child(c);
            if (child->data(0, Qt::UserRole).toString() != key)
                continue;
            group->setExpanded(true);
            m_tree->setCurrentItem(child);
            m_tree->scrollToItem(child);
            return;
        }
    }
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
