// SPDX-License-Identifier: GPL-3.0-or-later
// Picks a sensor from the catalogue, by group and name, with a filter. The picked sensor can
// be used for the selected item, or added as a new item of a chosen kind.
#pragma once

#include "sensor.h"
#include "profile.h"

#include <QDialog>

class AppController;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

class SensorPicker : public QDialog
{
    Q_OBJECT

public:
    // `app` is the running app: its readings fill the picker's Now column (nullptr: no values).
    SensorPicker(AppController *app, const QList<SensorInfo> &catalogue, bool hasSelection, QWidget *parent = nullptr);
    ~SensorPicker() override;

    QString key() const;          // the picked sensor's key
    // Selects a sensor when the picker opens (the one the selected item already uses). Nothing if it is not listed.
    void selectKey(const QString &key);
    ItemKind kind() const;        // the kind chosen for a new item
    bool addAsNew() const { return m_addNew_; }

private:
    void filter(const QString &text);
    void accept(bool addNew);
    void refreshValues();
    void showDetail();

    QLineEdit *m_search;
    QTreeWidget *m_tree;
    QComboBox *m_kind;
    QPushButton *m_useSelected;
    QPushButton *m_addNew;
    bool m_addNew_ = false;
    bool m_hasSelection = false;  // the button that closed the picker: true for "add as new"

    AppController *m_app = nullptr;
    QLabel *m_detail = nullptr;
};
