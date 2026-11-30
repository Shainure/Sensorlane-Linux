// SPDX-License-Identifier: GPL-3.0-or-later
#include "defaults_panel.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QSizePolicy>
#include <QHash>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace {

// The label a property has in the tab.
QString titleOf(const QString &property)
{
    static const QHash<QString, QString> titles = {
        {QStringLiteral("fontFamily"), QObject::tr("Font")},
        {QStringLiteral("fontSize"), QObject::tr("Size (px)")},
        {QStringLiteral("bold"), QObject::tr("Bold")},
        {QStringLiteral("align"), QObject::tr("Alignment")},
        {QStringLiteral("color"), QObject::tr("Text color")},
        {QStringLiteral("decimals"), QObject::tr("Decimal places")},
        {QStringLiteral("showUnit"), QObject::tr("Show unit")},
        {QStringLiteral("shadow"), QObject::tr("Shadow")},
        {QStringLiteral("shadowX"), QObject::tr("Shadow offset X (px)")},
        {QStringLiteral("shadowY"), QObject::tr("Shadow offset Y (px)")},
        {QStringLiteral("shadowColor"), QObject::tr("Shadow color")},
        {QStringLiteral("fill"), QObject::tr("Fill color")},
        {QStringLiteral("background"), QObject::tr("Track color")},
        {QStringLiteral("borderOn"), QObject::tr("Border")},
        {QStringLiteral("border"), QObject::tr("Border color")},
        {QStringLiteral("borderWidth"), QObject::tr("Border width (px)")},
        {QStringLiteral("radius"), QObject::tr("Corner radius (px)")},
        {QStringLiteral("min"), QObject::tr("Minimum value")},
        {QStringLiteral("max"), QObject::tr("Maximum value")},
        {QStringLiteral("startAngle"), QObject::tr("Start angle (°)")},
        {QStringLiteral("sweep"), QObject::tr("Sweep (°)")},
        {QStringLiteral("thickness"), QObject::tr("Thickness (px)")},
        {QStringLiteral("vertical"), QObject::tr("Vertical")},
        {QStringLiteral("area"), QObject::tr("Filled area")},
        {QStringLiteral("confirm"), QObject::tr("Ask before running")},
    };
    return titles.value(property, property);
}

QString kindTitle(ItemKind kind)
{
    switch (kind) {
    case ItemKind::Text: return QObject::tr("Text");
    case ItemKind::Rect: return QObject::tr("Rectangle");
    case ItemKind::Bar: return QObject::tr("Bar");
    case ItemKind::Gauge: return QObject::tr("Gauge");
    case ItemKind::Graph: return QObject::tr("Graph");
    case ItemKind::Button: return QObject::tr("Button");
    case ItemKind::Image: return QObject::tr("Image");
    }
    return {};
}

}  // namespace

DefaultsPanel::DefaultsPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    m_scope = new QComboBox;
    m_scope->addItem(tr("This profile"), true);
    m_scope->addItem(tr("This computer"), false);
    m_scope->setToolTip(tr("This profile: saved in the profile, used for this profile. "
                           "This computer: saved for you, used by every profile that does not set the value."));
    connect(m_scope, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_profileScope = m_scope->itemData(i).toBool();
        refresh();
    });
    layout->addWidget(new QLabel(tr("Scope")));
    layout->addWidget(m_scope);

    // One collapsible group per kind. Each property has a row: its control, where its value comes from,
    // and a reset icon.
    for (ItemKind kind : {ItemKind::Text, ItemKind::Rect, ItemKind::Bar, ItemKind::Gauge, ItemKind::Graph, ItemKind::Button}) {
        auto *header = new QToolButton;
        header->setText(kindTitle(kind));
        header->setCheckable(true);
        header->setChecked(false);
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setArrowType(Qt::RightArrow);
        header->setStyleSheet(QStringLiteral("QToolButton { font-weight: bold; text-align: left; }"));
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto *body = new QWidget;
        body->setMinimumWidth(0);
        auto *grid = new QGridLayout(body);
        grid->setContentsMargins(12, 0, 0, 6);
        int line = 0;
        for (const QString &property : defaultPropertiesOf(kind))
            buildRow(kind, property, grid, line);
        body->setVisible(false);
        connect(header, &QToolButton::toggled, this, [header, body](bool open) {
            body->setVisible(open);
            header->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        });
        layout->addWidget(header);
        layout->addWidget(body);
    }

    auto *apply = new QPushButton(tr("Apply to current panel"));
    apply->setToolTip(tr("Writes the values this profile or this computer sets to every item of that kind. "
                         "Values nobody set are left alone. Undo takes it back."));
    connect(apply, &QPushButton::clicked, this, [this] {
        if (onApply)
            onApply();
    });
    auto *restore = new QPushButton(tr("Restore built-in"));
    restore->setToolTip(tr("Puts this computer's defaults back to the built-in values. Profiles keep their own values."));
    connect(restore, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(this, tr("Restore built-in defaults"),
                                                  tr("Replace this computer's defaults with the built-in values? "
                                                     "Profiles that set their own values are not changed."));
        if (answer != QMessageBox::Yes)
            return;
        m_computer = builtinDefaults();
        if (onChanged)
            onChanged(m_profile, m_computer);
        refresh();
    });
    layout->addWidget(apply);
    layout->addWidget(restore);
    layout->addStretch(1);
}

void DefaultsPanel::buildRow(ItemKind kind, const QString &property, QGridLayout *grid, int &line)
{
    Row row;
    row.key = defaultKey(kind, property);
    row.property = property;
    auto *label = new QLabel(titleOf(property));
    row.origin = new QLabel;
    row.origin->setStyleSheet(QStringLiteral("color: palette(mid);"));
    row.origin->setToolTip(tr("Where the value comes from: the profile, the computer, or the built-in value."));
    row.reset = new QToolButton;
    row.reset->setIcon(QIcon::fromTheme(QStringLiteral("edit-undo"), QIcon::fromTheme(QStringLiteral("document-revert"))));
    row.reset->setToolTip(tr("Use the next default: the computer's, or the built-in one"));
    row.applyAll = new QToolButton;
    row.applyAll->setIcon(QIcon::fromTheme(QStringLiteral("dialog-ok-apply"), QIcon::fromTheme(QStringLiteral("go-bottom"))));
    row.applyAll->setToolTip(tr("Apply this value to every item of this kind (this property only)"));

    switch (defaultTypeOf(property)) {
    case DefaultType::Bool:
        row.control = new QCheckBox(tr("On"));
        break;
    case DefaultType::Number: {
        auto *spin = new QDoubleSpinBox;
        spin->setRange(-10000, 10000);
        spin->setDecimals(1);
        row.control = spin;
        break;
    }
    case DefaultType::Integer: {
        auto *spin = new QSpinBox;
        spin->setRange(0, 6);
        row.control = spin;
        break;
    }
    case DefaultType::Text:
        row.control = new QLineEdit;
        break;
    case DefaultType::Choice: {
        auto *combo = new QComboBox;
        for (const QString &choice : defaultChoicesOf(property))
            combo->addItem(choice, choice);
        row.control = combo;
        break;
    }
    case DefaultType::Color: {
        auto *button = new QPushButton;
        row.control = button;
        break;
    }
    }

    // Controls that write on change are wired here: the value is taken from the control into the scope.
    const QString key = row.key;
    auto writeKey = [this, key] {
        if (m_loading)
            return;
        for (const Row &r : m_rows)
            if (r.key == key)
                write(r);
    };
    if (auto *check = qobject_cast<QCheckBox *>(row.control))
        connect(check, &QCheckBox::toggled, this, writeKey);
    else if (auto *spin = qobject_cast<QDoubleSpinBox *>(row.control))
        connect(spin, &QDoubleSpinBox::valueChanged, this, writeKey);
    else if (auto *spin = qobject_cast<QSpinBox *>(row.control))
        connect(spin, &QSpinBox::valueChanged, this, writeKey);
    else if (auto *edit = qobject_cast<QLineEdit *>(row.control))
        connect(edit, &QLineEdit::editingFinished, this, writeKey);
    else if (auto *combo = qobject_cast<QComboBox *>(row.control))
        connect(combo, &QComboBox::currentIndexChanged, this, writeKey);
    else if (auto *button = qobject_cast<QPushButton *>(row.control))
        connect(button, &QPushButton::clicked, this, [this, button, property, writeKey] {
            if (pickColor(button, titleOf(property)))
                writeKey();
        });

    // The apply icon writes this one property, in use, to every item of the kind.
    connect(row.applyAll, &QToolButton::clicked, this, [this, key] {
        const Defaults e = effectiveDefaults(m_profileScope ? m_profile : Defaults(), m_computer);
        if (onApplyProperty)
            onApplyProperty(key, e.values.value(key));
    });

    // The reset icon is wired by key, so it finds its row whatever the order.
    connect(row.reset, &QToolButton::clicked, this, [this, key] {
        for (const Row &r : m_rows)
            if (r.key == key)
                resetRow(r);
    });

    // Compact rows: the panel is narrow, so the controls and icons take the least room they can.
    row.control->setMaximumWidth(84);
    label->setWordWrap(true);
    row.origin->setMinimumWidth(0);
    row.origin->setMaximumWidth(64);
    for (QToolButton *icon : {row.reset, row.applyAll}) {
        icon->setFixedSize(24, 24);
        icon->setAutoRaise(true);
    }
    // Without an icon theme the icons would be blank: a symbol keeps the button visible.
    if (row.reset->icon().isNull())
        row.reset->setText(QStringLiteral("\u21BA"));
    if (row.applyAll->icon().isNull())
        row.applyAll->setText(QStringLiteral("\u21CA"));
    grid->addWidget(label, line, 0);
    grid->addWidget(row.control, line, 1);
    grid->addWidget(row.origin, line, 2);
    grid->addWidget(row.reset, line, 3);
    grid->addWidget(row.applyAll, line, 4);
    grid->setColumnStretch(0, 1);
    ++line;
    m_rows.append(row);
}

void DefaultsPanel::setDefaults(const Defaults &profile, const Defaults &computer)
{
    m_profile = profile;
    m_computer = computer;
    refresh();
}

QString DefaultsPanel::originOf(const QString &key) const
{
    if (m_profileScope && m_profile.values.contains(key))
        return tr("profile");
    if (m_computer.values.contains(key))
        return tr("computer");
    return tr("built-in");
}

QVariant DefaultsPanel::valueOf(const Row &row) const
{
    switch (defaultTypeOf(row.property)) {
    case DefaultType::Bool: return qobject_cast<QCheckBox *>(row.control)->isChecked();
    case DefaultType::Number: return qobject_cast<QDoubleSpinBox *>(row.control)->value();
    case DefaultType::Integer: return qobject_cast<QSpinBox *>(row.control)->value();
    case DefaultType::Text: return qobject_cast<QLineEdit *>(row.control)->text();
    case DefaultType::Choice: return qobject_cast<QComboBox *>(row.control)->currentData();
    case DefaultType::Color: return row.control->property("colour");
    }
    return {};
}

void DefaultsPanel::showValue(const Row &row, const QVariant &value)
{
    switch (defaultTypeOf(row.property)) {
    case DefaultType::Bool: qobject_cast<QCheckBox *>(row.control)->setChecked(value.toBool()); break;
    case DefaultType::Number: qobject_cast<QDoubleSpinBox *>(row.control)->setValue(value.toDouble()); break;
    case DefaultType::Integer: qobject_cast<QSpinBox *>(row.control)->setValue(value.toInt()); break;
    case DefaultType::Text: qobject_cast<QLineEdit *>(row.control)->setText(value.toString()); break;
    case DefaultType::Choice: {
        auto *combo = qobject_cast<QComboBox *>(row.control);
        combo->setCurrentIndex(std::max(0, combo->findData(value.toString())));
        break;
    }
    case DefaultType::Color:
        showColor(qobject_cast<QPushButton *>(row.control), value.value<QColor>());
        row.control->setProperty("colour", value.value<QColor>());
        break;
    }
}

void DefaultsPanel::showColor(QPushButton *button, const QColor &color)
{
    // The code is written in black or white, whichever reads on the color.
    const bool light = color.lightness() > 127;
    button->setText(color.alpha() == 255 ? color.name(QColor::HexRgb) : color.name(QColor::HexArgb));
    button->setMinimumHeight(28);
    button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; }")
                              .arg(color.name(QColor::HexRgb), light ? QStringLiteral("#000000") : QStringLiteral("#ffffff")));
}

bool DefaultsPanel::pickColor(QPushButton *button, const QString &title)
{
    const QColor start = button->property("colour").value<QColor>();
    const QColor chosen = QColorDialog::getColor(start.isValid() ? start : Qt::black, this, title, QColorDialog::ShowAlphaChannel);
    if (!chosen.isValid())
        return false;
    button->setProperty("colour", chosen);
    showColor(button, chosen);
    return true;
}

void DefaultsPanel::refresh()
{
    m_loading = true;
    m_scope->setCurrentIndex(m_profileScope ? 0 : 1);
    const Defaults e = effectiveDefaults(m_profileScope ? m_profile : Defaults(), m_computer);
    for (const Row &row : m_rows) {
        showValue(row, e.values.value(row.key));
        row.origin->setText(originOf(row.key));
    }
    m_loading = false;
}

void DefaultsPanel::write(const Row &row)
{
    Defaults &target = m_profileScope ? m_profile : m_computer;
    target.values.insert(row.key, valueOf(row));
    if (onChanged)
        onChanged(m_profile, m_computer);
    refresh();
}

void DefaultsPanel::resetRow(const Row &row)
{
    // This profile: its value is removed, so the computer's (or the built-in) applies again.
    // This computer: its value goes back to the built-in one.
    if (m_profileScope) {
        m_profile.values.remove(row.key);
    } else {
        const Defaults built = builtinDefaults();
        m_computer.values.insert(row.key, built.values.value(row.key));
    }
    if (onChanged)
        onChanged(m_profile, m_computer);
    refresh();
}
