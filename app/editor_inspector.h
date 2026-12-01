// SPDX-License-Identifier: GPL-3.0-or-later
// The inspector: the properties of the selected item. A change is sent as a function that
// edits the item, with a label for the undo history. Each field is a small label above its
// control; fields are grouped, and only the groups for the item's kind are shown.
#pragma once

#include "profile.h"

#include <QDoubleSpinBox>
#include <QMap>
#include <QSpinBox>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QVBoxLayout;

// A field for the editor's panels: a small label above the control, which fills the width.
// An optional hint is a line of small text under the control, saying what the field means.
QWidget *editorField(const QString &label, QWidget *control, QWidget *parent = nullptr, const QString &hint = QString());
// A control with a restore-default icon button beside it, on one row. The button is made here.
QWidget *withRestore(QWidget *control, QPushButton *restore, const QString &tip);
QPushButton *restoreButton(const QString &tip);

// A row of fields side by side, sharing the width equally (like flex items).
QWidget *editorRow(const QList<QWidget *> &fields, QWidget *parent = nullptr);

// A group heading. Its space above is set by the panel that places it (setTopGap).
QLabel *editorGroupTitle(const QString &text, QWidget *parent = nullptr);

// Sets the space above a field, row or heading: the panels use it to space their parts.
void setTopGap(QWidget *w, int gap);

// Shows a color on a button: the color as the background, its code as the label, in black or white,
// whichever reads on the color. Used by every color button, so they all look and behave alike.
void styleColorButton(QPushButton *button, const QColor &color);

// A number box that can show "{multiple}" when the selected items differ. It reports only what the user
// types or steps (committed), never a value set by the inspector while it loads.
class MixedDoubleSpin : public QDoubleSpinBox
{
    Q_OBJECT
public:
    explicit MixedDoubleSpin(QWidget *parent = nullptr);
    void setMixed(bool mixed);
signals:
    void committed(double value);
protected:
    QString textFromValue(double value) const override;
    void stepBy(int steps) override;
private:
    bool m_mixed = false;
};

class MixedIntSpin : public QSpinBox
{
    Q_OBJECT
public:
    explicit MixedIntSpin(QWidget *parent = nullptr);
    void setMixed(bool mixed);
signals:
    void committed(int value);
protected:
    QString textFromValue(int value) const override;
    void stepBy(int steps) override;
private:
    bool m_mixed = false;
};

class Inspector : public QWidget
{
    Q_OBJECT

public:
    using Change = std::function<void(Item &)>;

    // One selected item, with what the Item tab needs to show about it.
    struct ItemView {
        const Item *item = nullptr;
        QString defaultUnit;  // the sensor's own unit (shown in Unit until overridden)
        QString sensorLabel;  // the sensor's readable name, shown under the key
    };

    explicit Inspector(QWidget *parent = nullptr);

    // Shows the properties of the selected items: one item shows all of its fields; several show the fields
    // of the kinds they all have, and a field the items disagree on shows {multiple}. Does not emit changes.
    // otherIds: the ids of the items not selected (an id must be unique). Empty views show nothing.
    void setItems(const QList<ItemView> &views, const QStringList &otherIds);
    // Shown instead of the properties when no single item is selected (several selected, or none).
    void setPlaceholder(const QString &text);
    // The single step of the position fields follows the grid's step (typed values are not snapped).
    void setStep(int step);
    // The defaults a restore button goes back to: the profile's, else the computer's, else the built-in ones.
    void setEffectiveDefaults(const Defaults &defaults);

signals:
    void edit(Inspector::Change change, const QString &label, const QString &mergeKey);
    void fitValueRequested();  // "Fit to value": the window measures what each item shows now
    void pickSensorRequested();
    void pickEntityRequested();  // a button's entity, picked from the Home Assistant entities

private:
    // A part of the panel shown for the kinds in its mask (one bit per ItemKind).
    struct Part { QWidget *widget; unsigned mask; };

    void addPart(QWidget *widget, unsigned mask);
    void addHeading(const QString &text, unsigned mask);
    QPushButton *colorButton(const QString &tooltip);
    void setColor(QPushButton *button, const QColor &c);
    void pickColor(QPushButton *button, const QString &label, std::function<void(Item &, const QColor &)> apply, bool withAlpha = true);
    void change(const QString &label, Change c, const QString &mergeKey = QString());
    void showPartsFor(unsigned kinds, bool many);
    void resetProperty(const QString &property);  // a restore button: the property back to its default, on each item
    Defaults m_effective;

    QVBoxLayout *m_layout;
    bool m_lastWasHeading = false;
    QList<Part> m_parts;
    QComboBox *m_kind;  // the item's type: changing it changes the kind, keeping position and id
    QLineEdit *m_id;
    QLineEdit *m_name;
    MixedDoubleSpin *m_x, *m_y, *m_w, *m_h;
    QCheckBox *m_visible;
    QLineEdit *m_key;
    QPushButton *m_pick;
    QComboBox *m_stat;
    QLineEdit *m_text;
    QLineEdit *m_font;
    MixedDoubleSpin *m_fontSize;
    QCheckBox *m_bold;
    QComboBox *m_align;
    MixedDoubleSpin *m_min, *m_max;
    MixedIntSpin *m_decimals;
    QLineEdit *m_unit;
    QPushButton *m_color, *m_fill, *m_background, *m_border;
    QCheckBox *m_track;
    QLabel *m_placeholder = nullptr;
    QLabel *m_keyName = nullptr;
    QString m_defaultUnit;
    QMap<QString, QString> m_defaultUnits;  // each selected item's sensor unit, by id: the Unit field is per item
    QPushButton *m_unitReset = nullptr;
    QPushButton *m_fit = nullptr;
    QPushButton *m_fitValue = nullptr;
    QCheckBox *m_shadow;
    MixedDoubleSpin *m_shadowX, *m_shadowY;
    QPushButton *m_shadowColor;
    QCheckBox *m_showUnit;  // the bar's track on or off (off is transparent)
    QCheckBox *m_hasBorder;
    MixedDoubleSpin *m_borderWidth, *m_radius;
    MixedDoubleSpin *m_startAngle, *m_sweep, *m_thickness;
    QCheckBox *m_area;
    QCheckBox *m_vertical = nullptr;
    QLineEdit *m_haEntity;
    QPushButton *m_haPick;
    QLineEdit *m_haService;
    QCheckBox *m_confirm;
    QLineEdit *m_image;
    QPushButton *m_imageBrowse;
    QPushButton *m_imageClear;
    QComboBox *m_imageFit;
    MixedIntSpin *m_opacity;
    QPushButton *m_opacityReset;
    QStringList m_otherIds;
    QString m_currentId;  // the id of the item shown
    bool m_loading = false;
    unsigned m_shownKey = ~0u;    // the kinds and count the parts were last shown for
};
