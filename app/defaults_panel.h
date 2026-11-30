// SPDX-License-Identifier: GPL-3.0-or-later
// The Defaults tab: a default for every property of every item kind, in one collapsible group per kind.
// Two scopes: "This profile" is saved in the profile; "This computer" is saved for you. A profile's own
// value wins for a property, else the computer's, else the built-in one.
#pragma once

#include "defaults.h"

#include <QVector>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

class DefaultsPanel : public QWidget
{
public:
    explicit DefaultsPanel(QWidget *parent = nullptr);

    // Shows the two tiers as they are now.
    void setDefaults(const Defaults &profile, const Defaults &computer);

    // A value changed: the new profile and computer defaults.
    std::function<void(const Defaults &profile, const Defaults &computer)> onChanged;
    // Apply to current panel: the values set by the profile or this computer are written to the items.
    std::function<void()> onApply;
    // One property's value (the one in use) written to every item of its kind. key: "<kind>.<property>".
    std::function<void(const QString &key, const QVariant &value)> onApplyProperty;

private:
    struct Row
    {
        QString key;        // "<kind>.<property>"
        QString property;
        QWidget *control = nullptr;
        QLabel *origin = nullptr;
        QToolButton *reset = nullptr;
        QToolButton *applyAll = nullptr;
    };

    void buildRow(ItemKind kind, const QString &property, QGridLayout *grid, int &line);
    void refresh();
    void write(const Row &row);                 // the control's value goes into the scope in use
    void resetRow(const Row &row);
    void showValue(const Row &row, const QVariant &value);
    QVariant valueOf(const Row &row) const;
    bool pickColor(QPushButton *button, const QString &title);
    static void showColor(QPushButton *button, const QColor &color);
    QString originOf(const QString &key) const;

    bool m_profileScope = true;
    bool m_loading = false;
    Defaults m_profile;
    Defaults m_computer;
    QComboBox *m_scope = nullptr;
    QVector<Row> m_rows;
};
