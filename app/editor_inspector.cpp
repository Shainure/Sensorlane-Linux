// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_inspector.h"

#include "profile_edit.h"

#include <QCheckBox>
#include <QApplication>
#include <QColorDialog>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QRectF>
#include <QLineEdit>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStyle>
#include <QStyle>
#include <QVBoxLayout>

#include "defaults.h"

#include <cmath>
#include <QFileDialog>
#include <QFileInfo>

namespace {

// Which kinds a part applies to, as a bit per kind.
constexpr unsigned bit(ItemKind k) { return 1u << static_cast<unsigned>(k); }
constexpr unsigned Text = bit(ItemKind::Text), Rect = bit(ItemKind::Rect), Bar = bit(ItemKind::Bar),
                   Gauge = bit(ItemKind::Gauge), Graph = bit(ItemKind::Graph);
constexpr unsigned Image = bit(ItemKind::Image);
constexpr unsigned Any = Text | Rect | Bar | Gauge | Graph | bit(ItemKind::Button) | Image;  // every kind has a type, an id, a position
constexpr unsigned Sensor = Text | Bar | Gauge | Graph;
constexpr unsigned Range = Bar | Gauge | Graph;
constexpr unsigned Button = bit(ItemKind::Button);
constexpr unsigned Labelled = Text | Button;  // kinds that show text
constexpr unsigned SingleOnly = 1u << 31;  // shown only when one item is selected (not for several)

void setTextIfChanged(QLineEdit *edit, const QString &text)
{
    if (edit->text() != text)
        edit->setText(text);  // setting the same text would move the cursor while the user types
}

MixedDoubleSpin *spin(double min, double max, int decimals, double step)
{
    auto *s = new MixedDoubleSpin;
    s->setRange(min, max);
    s->setDecimals(decimals);
    s->setSingleStep(step);
    s->setButtonSymbols(QAbstractSpinBox::PlusMinus);
    s->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return s;
}

// Controls that take the width of their field, and are never wider than the panel asks.
void fillWidth(QWidget *w)
{
    w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    w->setMinimumWidth(0);
}

// Two values are the same when the fields would show them the same: a number box shows two decimals,
// so a difference below that (floating-point noise, or a sub-pixel size) is not a difference the user sees.
bool sameValue(double a, double b)
{
    return std::abs(a - b) < 0.005;
}

template <typename T>
bool sameValue(const T &a, const T &b)
{
    return a == b;
}

bool isMixed(const QWidget *w)
{
    return w->property("mixed").toBool();
}

// A line edit showing {multiple} when the items disagree (the text is empty then, and the placeholder says why).
void setTextMixed(QLineEdit *edit, const QString &text, bool mixed)
{
    if (!edit->property("basePlaceholder").isValid())
        edit->setProperty("basePlaceholder", edit->placeholderText());
    edit->setProperty("mixed", mixed);
    edit->setPlaceholderText(mixed ? QObject::tr("{multiple}") : edit->property("basePlaceholder").toString());
    setTextIfChanged(edit, mixed ? QString() : text);
}

// A check box that is partly checked when the items disagree.
void checkMixed(QCheckBox *box, bool on, bool mixed)
{
    box->setTristate(mixed);
    box->setCheckState(mixed ? Qt::PartiallyChecked : on ? Qt::Checked : Qt::Unchecked);
}

// A drop-down with no choice when the items disagree (its placeholder says {multiple}).
void comboMixed(QComboBox *box, int index, bool mixed)
{
    box->setCurrentIndex(mixed ? -1 : index);
}

}  // namespace

MixedDoubleSpin::MixedDoubleSpin(QWidget *parent) : QDoubleSpinBox(parent)
{
    lineEdit()->setPlaceholderText(tr("{multiple}"));
    connect(lineEdit(), &QLineEdit::textEdited, this, [this] {
        // Only a number that reads fully is committed: a half-typed "-" must not write the old value everywhere.
        QString text = lineEdit()->text();
        int pos = lineEdit()->cursorPosition();
        if (text.isEmpty() || validate(text, pos) != QValidator::Acceptable)
            return;
        m_mixed = false;
        interpretText();
        emit committed(value());
    });
}

void MixedDoubleSpin::setMixed(bool mixed)
{
    m_mixed = mixed;
    lineEdit()->setText(mixed ? QString() : textFromValue(value()));
}

QString MixedDoubleSpin::textFromValue(double value) const
{
    return m_mixed ? QString() : QDoubleSpinBox::textFromValue(value);
}

void MixedDoubleSpin::stepBy(int steps)
{
    m_mixed = false;
    QDoubleSpinBox::stepBy(steps);
    emit committed(value());
}

MixedIntSpin::MixedIntSpin(QWidget *parent) : QSpinBox(parent)
{
    lineEdit()->setPlaceholderText(tr("{multiple}"));
    connect(lineEdit(), &QLineEdit::textEdited, this, [this] {
        QString text = lineEdit()->text();
        int pos = lineEdit()->cursorPosition();
        if (text.isEmpty() || validate(text, pos) != QValidator::Acceptable)
            return;
        m_mixed = false;
        interpretText();
        emit committed(value());
    });
}

void MixedIntSpin::setMixed(bool mixed)
{
    m_mixed = mixed;
    lineEdit()->setText(mixed ? QString() : textFromValue(value()));
}

QString MixedIntSpin::textFromValue(int value) const
{
    return m_mixed ? QString() : QSpinBox::textFromValue(value);
}

void MixedIntSpin::stepBy(int steps)
{
    m_mixed = false;
    QSpinBox::stepBy(steps);
    emit committed(value());
}

namespace {
// Labels and hints: the text color at about 70% opacity, as InfoPanel does (its Opacity = 0.7).
// Dark themes make the palette's "mid" color too dark to read.
void setMutedText(QLabel *label)
{
    QPalette palette = label->palette();
    QColor color = palette.color(QPalette::WindowText);
    color.setAlpha(180);
    palette.setColor(QPalette::WindowText, color);
    label->setPalette(palette);
}

// The info icon: a round outline with an "i", in the label's color, 16 px across. Hovering shows
// the hint at once; a click pins it open until the next click.
class InfoIcon : public QWidget
{
public:
    explicit InfoIcon(const QString &hint, QWidget *parent = nullptr) : QWidget(parent), m_hint(hint)
    {
        setFixedSize(16, 16);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
    }

    ~InfoIcon() override { delete m_bubble; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        QColor color = palette().color(QPalette::WindowText);
        color.setAlpha(180);
        p.setPen(QPen(color, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(rect()).adjusted(0.6, 0.6, -0.6, -0.6));
        QFont font = p.font();
        font.setBold(true);
        font.setPixelSize(10);
        p.setFont(font);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("i"));
    }

    void enterEvent(QEnterEvent *) override { showBubble(); }

    void leaveEvent(QEvent *) override
    {
        if (!m_pinned)
            hideBubble();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        m_pinned = !m_pinned;
        if (m_pinned)
            showBubble();
        else
            hideBubble();
    }

private:
    // A small popup of our own: Qt's tooltip waits for the system's delay and closes on a button release.
    void showBubble()
    {
        if (!m_bubble) {
            m_bubble = new QLabel(m_hint, nullptr, Qt::ToolTip | Qt::FramelessWindowHint);
            m_bubble->setWordWrap(true);
            m_bubble->setMaximumWidth(260);
            m_bubble->setMargin(8);
            m_bubble->setAttribute(Qt::WA_ShowWithoutActivating, true);
            m_bubble->setStyleSheet(QStringLiteral("background: palette(window); border: 1px solid palette(mid); border-radius: 4px;"));
        }
        m_bubble->adjustSize();
        m_bubble->move(mapToGlobal(QPoint(width() + 6, -4)));
        m_bubble->show();
    }

    void hideBubble()
    {
        if (m_bubble)
            m_bubble->hide();
    }

    QString m_hint;
    QLabel *m_bubble = nullptr;
    bool m_pinned = false;
};
}  // namespace

QWidget *editorField(const QString &label, QWidget *control, QWidget *parent, const QString &hint)
{
    auto *box = new QWidget(parent);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(3);  // the label sits just above its control, clear of the info icon
    // The label line: the name, and an info icon whose tooltip is the hint. Fields stay the same height this way.
    auto *titleLine = new QWidget;
    auto *titleLayout = new QHBoxLayout(titleLine);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(4);
    auto *title = new QLabel(label);
    QFont small = title->font();
    small.setPointSizeF(small.pointSizeF() * 0.95);
    title->setFont(small);
    setMutedText(title);
    titleLayout->addWidget(title);
    if (!hint.isEmpty())
        titleLayout->addWidget(new InfoIcon(hint));  // right after the label's text
    titleLayout->addStretch(1);
    layout->addWidget(titleLine);
    layout->addWidget(control);
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    return box;
}

QPushButton *restoreButton(const QString &tip)
{
    // The same restore icon as the Defaults tab.
    auto *button = new QPushButton;
    button->setIcon(QIcon::fromTheme(QStringLiteral("edit-undo"), QIcon::fromTheme(QStringLiteral("document-revert"))));
    if (button->icon().isNull())
        button->setText(QString::fromUtf8("\u21BA"));  // no icon theme: a symbol instead
    button->setToolTip(tip);
    button->setFixedWidth(button->sizeHint().height() + 8);
    return button;
}

QWidget *withRestore(QWidget *control, QPushButton *restore, const QString &tip)
{
    restore->setToolTip(tip);
    QWidget *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(control, 1);
    layout->addWidget(restore);
    return row;
}

QWidget *editorRow(const QList<QWidget *> &fields, QWidget *parent)
{
    auto *box = new QWidget(parent);
    auto *layout = new QHBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    for (QWidget *f : fields)
        layout->addWidget(f, 1);  // equal shares: each field takes the same width
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    return box;
}

QLabel *editorGroupTitle(const QString &text, QWidget *parent)
{
    auto *title = new QLabel(text, parent);
    QFont heading = title->font();
    heading.setWeight(QFont::DemiBold);  // a section heading: semibold, the normal size
    title->setFont(heading);
    return title;
}

void setTopGap(QWidget *w, int gap)
{
    if (QLayout *layout = w->layout())
        layout->setContentsMargins(0, gap, 0, 0);
    else
        w->setContentsMargins(0, gap, 0, 0);
}

Inspector::Inspector(QWidget *parent) : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_placeholder = new QLabel;
    m_placeholder->setWordWrap(true);
    m_placeholder->setMargin(12);
    setMutedText(m_placeholder);
    m_layout->addWidget(m_placeholder);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);  // each part sets its own space above it (addPart, addHeading)

    m_kind = new QComboBox;
    m_kind->addItem(tr("Text"), static_cast<int>(ItemKind::Text));
    m_kind->addItem(tr("Rectangle"), static_cast<int>(ItemKind::Rect));
    m_kind->addItem(tr("Bar"), static_cast<int>(ItemKind::Bar));
    m_kind->addItem(tr("Gauge"), static_cast<int>(ItemKind::Gauge));
    m_kind->addItem(tr("Graph"), static_cast<int>(ItemKind::Graph));
    m_kind->addItem(tr("Button"), static_cast<int>(ItemKind::Button));
    m_kind->addItem(tr("Image"), static_cast<int>(ItemKind::Image));
    m_id = new QLineEdit;
    m_name = new QLineEdit;
    m_x = spin(-16384, 16384, 0, 1);
    m_y = spin(-16384, 16384, 0, 1);
    m_w = spin(0, 16384, 0, 1);  // shows the item's size as it is; a size the user types is raised to the minimum
    m_h = spin(0, 16384, 0, 1);
    m_visible = new QCheckBox(tr("On"));

    m_key = new QLineEdit;
    m_key->setPlaceholderText(tr("sensor key"));
    m_pick = new QPushButton;
    m_pick->setIcon(QIcon::fromTheme(QStringLiteral("edit-find"), style()->standardIcon(QStyle::SP_FileDialogContentsView)));
    m_pick->setToolTip(tr("Pick a sensor"));
    m_pick->setFixedWidth(m_pick->sizeHint().height() + 8);
    m_stat = new QComboBox;
    m_stat->addItems({tr("now"), tr("min"), tr("max"), tr("avg")});
    m_stat->setPlaceholderText(tr("{multiple}"));

    m_text = new QLineEdit;
    m_text->setToolTip(tr("{value} is the number or text, {unit} the unit"));
    m_font = new QLineEdit;
    m_fontSize = spin(1, 2048, 0, 1);
    m_bold = new QCheckBox(tr("On"));
    m_align = new QComboBox;
    m_align->addItems({tr("left"), tr("center"), tr("right")});
    m_align->setPlaceholderText(tr("{multiple}"));

    m_min = spin(-1e9, 1e9, 2, 1);
    m_max = spin(-1e9, 1e9, 2, 1);
    m_decimals = new MixedIntSpin;
    m_decimals->setRange(0, 6);
    m_unit = new QLineEdit;
    m_unit->setMaximumWidth(110);
    m_unitReset = new QPushButton;
    m_unitReset->setIcon(QIcon::fromTheme(QStringLiteral("edit-undo"), QIcon::fromTheme(QStringLiteral("document-revert"))));
    m_unitReset->setToolTip(tr("Restore the sensor's unit"));
    m_unitReset->setFixedWidth(m_unitReset->sizeHint().height() + 4);
    m_fit = new QPushButton(tr("Fit to text"));
    m_fit->setToolTip(tr("Set the width to fit the widest value the item usually shows: three digits, its decimals, its unit."));
    m_fitValue = new QPushButton(tr("Fit to value"));
    m_fitValue->setToolTip(tr("Set the width to the text the item shows now. Text wider than its box is still drawn in full."));

    m_color = colorButton(tr("Text color"));
    m_fill = colorButton(tr("Fill color"));
    m_background = colorButton(tr("Track color"));
    m_border = colorButton(tr("Border color"));
    m_track = new QCheckBox(tr("On"));
    m_shadow = new QCheckBox(tr("On"));
    m_shadowX = spin(-200, 200, 0, 1);
    m_shadowY = spin(-200, 200, 0, 1);
    m_shadowColor = colorButton(tr("Shadow color"));
    m_showUnit = new QCheckBox(tr("On"));
    m_hasBorder = new QCheckBox(tr("On"));
    m_borderWidth = spin(0, 100, 1, 0.5);
    m_radius = spin(0, 1000, 1, 1);

    m_startAngle = spin(-360, 360, 0, 5);
    m_sweep = spin(-360, 360, 0, 5);
    m_thickness = spin(1, 500, 0, 1);
    m_area = new QCheckBox(tr("On"));
    m_vertical = new QCheckBox(tr("On"));

    m_haEntity = new QLineEdit;
    m_haEntity->setPlaceholderText(tr("light.kitchen"));
    m_haPick = new QPushButton;
    m_haPick->setIcon(QIcon::fromTheme(QStringLiteral("edit-find"), style()->standardIcon(QStyle::SP_FileDialogContentsView)));
    m_haPick->setToolTip(tr("Pick a Home Assistant entity"));
    m_haPick->setFixedWidth(m_haPick->sizeHint().height() + 8);
    m_haService = new QLineEdit;
    m_haService->setPlaceholderText(tr("light.toggle"));
    m_confirm = new QCheckBox(tr("On"));

    m_image = new QLineEdit;
    m_image->setPlaceholderText(tr("no picture"));
    m_image->setReadOnly(true);
    m_imageBrowse = new QPushButton;
    m_imageBrowse->setIcon(QIcon::fromTheme(QStringLiteral("document-open"), style()->standardIcon(QStyle::SP_DialogOpenButton)));
    m_imageBrowse->setToolTip(tr("Choose a picture"));
    m_imageBrowse->setFixedWidth(m_imageBrowse->sizeHint().height() + 8);
    m_imageClear = new QPushButton;
    m_imageClear->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear"), style()->standardIcon(QStyle::SP_DialogResetButton)));
    m_imageClear->setToolTip(tr("Remove the picture"));
    m_imageClear->setFixedWidth(m_imageClear->sizeHint().height() + 8);
    m_imageFit = new QComboBox;
    m_imageFit->addItem(tr("contain (whole picture)"), QStringLiteral("contain"));
    m_imageFit->addItem(tr("cover (fill, cropped)"), QStringLiteral("cover"));
    m_imageFit->addItem(tr("stretch"), QStringLiteral("stretch"));
    m_imageFit->setPlaceholderText(tr("{multiple}"));
    m_opacity = new MixedIntSpin;
    m_opacity->setRange(0, 100);
    m_opacity->setSuffix(tr(" %"));
    m_opacityReset = restoreButton(tr("Restore 100 %"));

    // A restore button beside a control: the property goes back to its default (see resetProperty).
    auto resettable = [this](QWidget *control, const char *property) {
        QPushButton *button = restoreButton(tr("Restore the default"));
        const QString name = QString::fromLatin1(property);
        connect(button, &QPushButton::clicked, this, [this, name] { resetProperty(name); });
        return withRestore(control, button, tr("Restore the default"));
    };

    // The panel, group by group. Every control has a label above it, and some a hint below.
    addHeading(tr("Item"), Any);
    addPart(editorField(tr("Type"), m_kind, nullptr, tr("Changing the type keeps the position, size and id.")), Any | SingleOnly);
    addPart(editorField(tr("Id"), m_id, nullptr, tr("Used in saved files. Letters, digits, dot, _ and -.")), Any | SingleOnly);
    addPart(editorField(tr("Name"), m_name, nullptr, tr("A name for the list. Not drawn.")), Any | SingleOnly);
    addPart(editorField(tr("Shown"), resettable(m_visible, "visible")), Any);

    addHeading(tr("Position and size"), Any);
    addPart(editorRow({editorField(tr("X (px)"), m_x, nullptr, tr("From the canvas's left edge.")),
                       editorField(tr("Y (px)"), m_y, nullptr, tr("From the canvas's top edge."))}), Any);
    addPart(editorRow({editorField(tr("Width (px)"), m_w), editorField(tr("Height (px)"), m_h)}), Any);
    addPart(editorField(tr("Width"), editorRow({m_fit, m_fitValue}), nullptr,
                        tr("Width matters for alignment only: text wider than its box is still drawn in full.")), Text);

    QWidget *keyControl = new QWidget;
    auto *keyLayout = new QHBoxLayout(keyControl);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);
    keyLayout->addWidget(m_key, 1);
    keyLayout->addWidget(m_pick);
    addHeading(tr("Sensor"), Sensor);
    m_keyName = new QLabel;
    m_keyName->setWordWrap(true);
    setMutedText(m_keyName);
    addPart(editorField(tr("Sensor"), keyControl, nullptr, tr("The reading this item shows. Pick one with the magnifier.")), Sensor);
    addPart(m_keyName, Sensor | SingleOnly);
    addPart(editorField(tr("Value to show"), resettable(m_stat, "stat"),
                        nullptr, tr("now: the reading now. min, max, avg: since the editor was opened.")), Sensor);

    addHeading(tr("Text"), Text);
    addPart(editorField(tr("Text pattern"), resettable(m_text, "text"), nullptr,
                        tr("{value} is the number or text, {unit} is the unit. Example: CPU {value}{unit}")), Text);
    addPart(editorRow({editorField(tr("Font"), resettable(m_font, "fontFamily")), editorField(tr("Size (px)"), resettable(m_fontSize, "fontSize"))}), Labelled);
    addPart(editorField(tr("Bold"), resettable(m_bold, "bold")), Labelled);
    addPart(editorField(tr("Alignment"), resettable(m_align, "align"), nullptr, tr("Text is aligned in its width. A button always centers its label.")), Text);
    addPart(editorField(tr("Text color"), resettable(m_color, "color")), Text | Button);

    addHeading(tr("Shadow"), Text);
    addPart(editorField(tr("Shadow"), resettable(m_shadow, "shadow"), nullptr,
                        tr("A copy of the text in another color, drawn under it and moved by the offsets.")), Text);
    addPart(editorRow({editorField(tr("Offset X (px)"), resettable(m_shadowX, "shadowX")), editorField(tr("Offset Y (px)"), resettable(m_shadowY, "shadowY"))}), Text);
    addPart(editorField(tr("Shadow color"), resettable(m_shadowColor, "shadowColor")), Text);

    addHeading(tr("Value"), Text);
    addPart(editorField(tr("Decimal places"), resettable(m_decimals, "decimals"), nullptr, tr("0 shows 2 for 2.8.")), Text);
    auto *unitBox = new QWidget;
    auto *unitRow = new QHBoxLayout(unitBox);
    unitRow->setContentsMargins(0, 0, 0, 0);
    unitRow->addWidget(m_unit);
    unitRow->addWidget(m_unitReset);
    unitRow->addStretch(1);
    addPart(editorField(tr("Unit"), unitBox, nullptr, tr("The sensor's unit, shown here. Change it freely; the reset button brings the sensor's back.")), Text);
    addPart(editorField(tr("Show unit"), resettable(m_showUnit, "showUnit")), Text);

    addHeading(tr("Scale"), Range);

    addPart(editorRow({editorField(tr("Minimum value"), resettable(m_min, "min")), editorField(tr("Maximum value"), resettable(m_max, "max"))}), Range);

    addHeading(tr("Colors"), Rect | Bar | Gauge | Graph);
    addPart(editorField(tr("Fill color"), resettable(m_fill, "fill"), nullptr, tr("The bar, arc or line.")), Rect | Bar | Gauge | Graph | Button);
    addPart(editorField(tr("Track"), resettable(m_track, "background"), nullptr, tr("The empty part of a bar or arc. Off means transparent.")), Bar | Gauge);
    addPart(editorField(tr("Track color"), resettable(m_background, "background")), Bar | Gauge);

    addHeading(tr("Shape"), Rect | Bar);
    addPart(editorField(tr("Corner radius (px)"), resettable(m_radius, "radius")), Rect | Bar | Button);
    addPart(editorField(tr("Border"), resettable(m_hasBorder, "borderOn")), Rect | Bar | Button);
    addPart(editorRow({editorField(tr("Border color"), resettable(m_border, "border")), editorField(tr("Border width (px)"), resettable(m_borderWidth, "borderWidth"))}), Rect | Bar | Button);
    addPart(editorField(tr("Vertical"), resettable(m_vertical, "vertical"), nullptr, tr("The bar fills from the bottom up.")), Bar);

    addHeading(tr("Arc"), Gauge);
    addPart(editorRow({editorField(tr("Start (degrees)"), resettable(m_startAngle, "startAngle"), nullptr, tr("0 is at 3 o'clock.")),
                       editorField(tr("Length (degrees)"), resettable(m_sweep, "sweep"))}), Gauge);
    addPart(editorField(tr("Thickness (px)"), resettable(m_thickness, "thickness")), Gauge);

    QWidget *entityControl = new QWidget;
    auto *entityLayout = new QHBoxLayout(entityControl);
    entityLayout->setContentsMargins(0, 0, 0, 0);
    entityLayout->setSpacing(6);
    entityLayout->addWidget(m_haEntity, 1);
    entityLayout->addWidget(m_haPick);
    addHeading(tr("Action"), Button);
    addPart(editorField(tr("Entity"), entityControl, nullptr, tr("The Home Assistant entity the button controls.")), Button);
    addPart(editorField(tr("Service"), m_haService, nullptr,
                        tr("What to do, as domain.service: light.toggle, light.turn_on, switch.turn_off, script.turn_on.")), Button);
    addPart(editorField(tr("Ask before running"), resettable(m_confirm, "confirm"), nullptr, tr("Shows a question before the action runs.")), Button);

    addHeading(tr("Graph"), Graph);
    addPart(editorField(tr("Area"), resettable(m_area, "area")), Graph);

    QWidget *pictureControl = new QWidget;
    auto *pictureLayout = new QHBoxLayout(pictureControl);
    pictureLayout->setContentsMargins(0, 0, 0, 0);
    pictureLayout->setSpacing(6);
    pictureLayout->addWidget(m_image, 1);
    pictureLayout->addWidget(m_imageBrowse);
    pictureLayout->addWidget(m_imageClear);
    addHeading(tr("Picture"), Image);
    addPart(editorField(tr("File"), pictureControl, nullptr, tr("A decorative picture. It shows no sensor.")), Image);
    addPart(editorField(tr("Fit"), resettable(m_imageFit, "imageFit"), nullptr,
                        tr("contain: the whole picture, centred. cover: fills the item, cut at its edges. stretch: fills, distorted.")), Image);
    addPart(editorField(tr("Opacity"), withRestore(m_opacity, m_opacityReset, tr("Restore 100 %")), nullptr,
                        tr("0 % is invisible, 100 % is solid.")), Image);
    m_layout->addStretch(1);

    // Every control reports its change as an edit. While an item is loading, nothing is sent.
    connect(m_id, &QLineEdit::editingFinished, this, [this] {
        if (m_loading)
            return;
        const QString id = m_id->text().trimmed();
        if (id == m_currentId)
            return;
        const bool valid = QRegularExpression(QStringLiteral("^[A-Za-z0-9_.-]{1,64}$")).match(id).hasMatch();
        if (!valid || m_otherIds.contains(id)) {
            // Say why, and put the old id back: a silent refusal looks like a bug.
            QMessageBox::warning(this, tr("Id not changed"),
                                 valid ? tr("Another item already has the id \"%1\".").arg(id)
                                       : tr("\"%1\" is not a valid id. Use letters, digits, dot, underscore or dash (up to 64).").arg(id));
            m_loading = true;
            m_id->setText(m_currentId);
            m_loading = false;
            return;
        }
        change(tr("Rename"), [id](Item &i) { i.id = id; });
    });
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading) change(tr("Rename item"), [n = m_name->text()](Item &i) { i.name = n; });
    });
    for (MixedDoubleSpin *s : {m_x, m_y, m_w, m_h}) {
        connect(s, &MixedDoubleSpin::committed, this, [this, s] {
            if (m_loading) return;
            // A typed size below the minimum is raised to it (an item keeps a size it can be seen at).
            const bool sized = s == m_w || s == m_h;
            const double v = sized ? std::max(MinItemSize, s->value()) : s->value();
            const bool moves = s == m_x || s == m_y;
            const bool horizontal = s == m_x || s == m_w;
            change(moves ? tr("Move") : tr("Resize"), [horizontal, moves, v](Item &i) {
                QRectF r = i.rect;
                if (moves && horizontal) r.moveLeft(v);
                else if (moves) r.moveTop(v);
                else if (horizontal) r.setWidth(v);
                else r.setHeight(v);
                i.rect = r;
            }, QStringLiteral("rect"));
        });
    }
    connect(m_kind, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_loading)
            return;
        if (idx < 0)
            return;
        const ItemKind kind = static_cast<ItemKind>(m_kind->itemData(idx).toInt());
        change(tr("Type"), [kind](Item &i) {
            i.kind = kind;
            if (kind == ItemKind::Button) {
                // A button needs an entity and a service: take the entity from a Home Assistant binding, if any.
                if (i.haEntity.isEmpty() && i.binding.key.startsWith(QLatin1String("ha/")))
                    i.haEntity = i.binding.key.mid(3);
                if (i.haService.isEmpty())
                    i.haService = QStringLiteral("homeassistant.toggle");
            }
        });
    });
    connect(m_visible, &QCheckBox::clicked, this, [this](bool on) { if (!m_loading) change(tr("Visibility"), [on](Item &i) { i.visible = on; }); });
    connect(m_key, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && !isMixed(m_key)) change(tr("Sensor"), [k = m_key->text().trimmed()](Item &i) { i.binding.key = k; });
    });
    connect(m_pick, &QPushButton::clicked, this, [this] { emit pickSensorRequested(); });
    connect(m_haPick, &QPushButton::clicked, this, [this] { emit pickEntityRequested(); });
    connect(m_haEntity, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && !isMixed(m_haEntity)) change(tr("Entity"), [e = m_haEntity->text().trimmed()](Item &i) { i.haEntity = e; });
    });
    connect(m_haService, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && !isMixed(m_haService)) change(tr("Service"), [v = m_haService->text().trimmed()](Item &i) { i.haService = v; });
    });
    connect(m_confirm, &QCheckBox::clicked, this, [this](bool on) { if (!m_loading) change(tr("Ask before running"), [on](Item &i) { i.confirm = on; }); });
    connect(m_imageBrowse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose a picture"), QString(),
                                                          tr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp)"));
        if (!path.isEmpty())
            change(tr("Picture"), [path](Item &i) { i.image = path; });
    });
    connect(m_imageClear, &QPushButton::clicked, this, [this] { change(tr("Remove picture"), [](Item &i) { i.image.clear(); }); });
    connect(m_imageFit, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_loading || idx < 0) return;
        const QString fit = m_imageFit->itemData(idx).toString();
        change(tr("Picture fit"), [fit](Item &i) { i.imageFit = fit; });
    });
    connect(m_opacity, &MixedIntSpin::committed, this, [this](int v) {
        if (!m_loading) change(tr("Opacity"), [v](Item &i) { i.opacity = v / 100.0; }, QStringLiteral("opacity"));
    });
    connect(m_opacityReset, &QPushButton::clicked, this, [this] { change(tr("Opacity"), [](Item &i) { i.opacity = 1.0; }); });
    connect(m_stat, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!m_loading && idx >= 0) change(tr("Value"), [idx](Item &i) { i.binding.stat = static_cast<Stat>(idx); });
    });
    connect(m_text, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && !isMixed(m_text)) change(tr("Text"), [t = m_text->text()](Item &i) { i.text = t; });
    });
    connect(m_font, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && !isMixed(m_font)) change(tr("Font"), [f = m_font->text()](Item &i) { i.fontFamily = f; });
    });
    connect(m_fontSize, &MixedDoubleSpin::committed, this, [this](double v) {
        if (!m_loading) change(tr("Font size"), [v](Item &i) { i.fontSize = v; }, QStringLiteral("fontSize"));
    });
    connect(m_bold, &QCheckBox::clicked, this, [this](bool on) { if (!m_loading) change(tr("Bold"), [on](Item &i) { i.bold = on; }); });
    connect(m_align, &QComboBox::currentIndexChanged, this, [this](int idx) {
        static const char *names[] = {"left", "center", "right"};
        if (!m_loading && idx >= 0) change(tr("Align"), [idx](Item &i) { i.align = QLatin1String(names[idx]); });
    });
    connect(m_min, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Minimum"), [v](Item &i) { i.min = v; }, QStringLiteral("min")); });
    connect(m_max, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Maximum"), [v](Item &i) { i.max = v; }, QStringLiteral("max")); });
    connect(m_decimals, &MixedIntSpin::committed, this, [this](int v) { if (!m_loading) change(tr("Decimals"), [v](Item &i) { i.decimals = v; }, QStringLiteral("decimals")); });
    connect(m_showUnit, &QCheckBox::clicked, this, [this](bool on) { if (!m_loading) change(tr("Show unit"), [on](Item &i) { i.showUnit = on; }); });
    connect(m_unitReset, &QPushButton::clicked, this, [this] {
        if (m_loading)
            return;
        change(tr("Unit"), [](Item &i) { i.unit.clear(); });
        setTextIfChanged(m_unit, m_defaultUnit);
    });
    connect(m_fitValue, &QPushButton::clicked, this, [this] { emit fitValueRequested(); });
    connect(m_fit, &QPushButton::clicked, this, [this] {
        // Each item is fitted to its own text, font and unit (the selected items may differ).
        change(tr("Fit width"), [defaults = m_defaultUnits, fallback = m_defaultUnit](Item &i) {
            const QString d = defaults.value(i.id, fallback);
            i.rect.setWidth(fitTextWidth(i, i.unit.isEmpty() ? d : i.unit));
        });
    });
    connect(m_unit, &QLineEdit::editingFinished, this, [this] {
        // The sensor's own unit is stored as "no override", so a later change of the sensor's unit still applies.
        if (!m_loading && !isMixed(m_unit)) {
            // Each item's own sensor unit: an override equal to it is stored as "no override".
            change(tr("Unit"), [u = m_unit->text().trimmed(), defaults = m_defaultUnits, fallback = m_defaultUnit](Item &i) {
                const QString d = defaults.value(i.id, fallback);
                i.unit = (u == d) ? QString() : u;
            });
        }
    });
    connect(m_hasBorder, &QCheckBox::clicked, this, [this](bool on) {
        // Same rule as the defaults: a border needs a color and a width to be drawn.
        if (!m_loading) change(tr("Border"), [on](Item &i) {
            i.border = on ? (i.border.isValid() ? i.border : QColor(Qt::white)) : QColor();
            if (on && i.borderWidth <= 0)
                i.borderWidth = 1;
        });
    });
    connect(m_vertical, &QCheckBox::clicked, this, [this](bool on) { if (!m_loading) change(tr("Vertical"), [on](Item &i) { i.vertical = on; }); });
    connect(m_borderWidth, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Border width"), [v](Item &i) { i.borderWidth = v; }, QStringLiteral("borderWidth")); });
    connect(m_radius, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Corner radius"), [v](Item &i) { i.radius = v; }, QStringLiteral("radius")); });
    connect(m_startAngle, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Start angle"), [v](Item &i) { i.startAngle = v; }, QStringLiteral("startAngle")); });
    connect(m_sweep, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Sweep"), [v](Item &i) { i.sweep = v; }, QStringLiteral("sweep")); });
    connect(m_thickness, &MixedDoubleSpin::committed, this, [this](double v) { if (!m_loading) change(tr("Thickness"), [v](Item &i) { i.thickness = v; }, QStringLiteral("thickness")); });
    connect(m_area, &QCheckBox::clicked, this, [this](bool on) { if (!m_loading) change(tr("Fill under the line"), [on](Item &i) { i.area = on; }); });

    pickColor(m_color, tr("Text color"), [](Item &i, const QColor &c) { i.color = c; });
    pickColor(m_shadowColor, tr("Shadow color"), [](Item &i, const QColor &c) { i.shadowColor = c; });
    connect(m_shadow, &QCheckBox::clicked, this, [this](bool on) {
        if (m_loading)
            return;
        change(tr("Shadow"), [on](Item &i) {
            if (!on) {
                i.shadowColor = QColor();  // invalid: no shadow
                return;
            }
            if (!i.shadowColor.isValid())
                i.shadowColor = QColor(0, 0, 0, 170);
            if (i.shadowOffset.isNull())
                i.shadowOffset = QPointF(2, 2);
        });
    });
    connect(m_shadowX, &MixedDoubleSpin::committed, this, [this](double v) {
        if (!m_loading) change(tr("Shadow offset"), [v](Item &i) { i.shadowOffset.setX(v); }, QStringLiteral("shadowX"));
    });
    connect(m_shadowY, &MixedDoubleSpin::committed, this, [this](double v) {
        if (!m_loading) change(tr("Shadow offset"), [v](Item &i) { i.shadowOffset.setY(v); }, QStringLiteral("shadowY"));
    });
    pickColor(m_fill, tr("Fill color"), [](Item &i, const QColor &c) { i.fill = c; });
    connect(m_track, &QCheckBox::clicked, this, [this](bool on) {
        if (m_loading)
            return;
        change(tr("Track"), [on](Item &i) {
            QColor c = i.background;
            if (on) {
                // Keep the color it had (turning off only makes it transparent). A never-set track is black with alpha 0.
                if (c.rgb() == 0 && c.alpha() == 0)
                    c = QColor(0x2a, 0x2a, 0x30);
                c.setAlpha(255);
            } else {
                c.setAlpha(0);
            }
            i.background = c;
        });
    });
    pickColor(m_background, tr("Track color"), [](Item &i, const QColor &c) { i.background = c; }, false);
    pickColor(m_border, tr("Border color"), [](Item &i, const QColor &c) { i.border = c; });
    // Typing in a {multiple} field makes it the user's value; the check boxes are plain switches after a click.
    for (QLineEdit *edit : {m_key, m_text, m_font, m_unit, m_haEntity, m_haService})
        connect(edit, &QLineEdit::textEdited, this, [edit] { edit->setProperty("mixed", false); });
    for (QCheckBox *box : {m_visible, m_bold, m_showUnit, m_hasBorder, m_vertical, m_area, m_confirm, m_shadow, m_track})
        connect(box, &QCheckBox::clicked, this, [box] { box->setTristate(false); });
    setItems({}, {});
}

void Inspector::addPart(QWidget *widget, unsigned mask)
{
    // A field after a heading: 10 px. After another field: 20 px. The first part: none.
    const bool first = m_parts.isEmpty();
    setTopGap(widget, first ? 0 : m_lastWasHeading ? 10 : 20);
    widget->setParent(this);
    m_layout->addWidget(widget);
    m_parts.append(Part{widget, mask});
    m_lastWasHeading = false;
}

void Inspector::addHeading(const QString &text, unsigned mask)
{
    // A heading: 10 px above it, from the field before (or none at the top); 10 px to the fields after.
    QLabel *title = editorGroupTitle(text, this);
    setTopGap(title, m_parts.isEmpty() ? 0 : 10);
    m_layout->addWidget(title);
    m_parts.append(Part{title, mask});
    m_lastWasHeading = true;
}

QPushButton *Inspector::colorButton(const QString &tooltip)
{
    auto *b = new QPushButton;
    b->setToolTip(tooltip);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    b->setMinimumHeight(28);  // tall enough to read and to click
    return b;
}

void styleColorButton(QPushButton *button, const QColor &c)
{
    button->setMinimumHeight(28);
    button->setText(c.isValid() ? c.name(c.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb) : QObject::tr("none"));
    button->setStyleSheet(c.isValid() ? QStringLiteral("QPushButton { text-align: left; padding-left: 8px; background: %1; color: %2; }")
                                            .arg(c.name(QColor::HexRgb), c.lightness() > 127 ? QStringLiteral("#000000") : QStringLiteral("#ffffff"))
                                      : QString());
}

void Inspector::setColor(QPushButton *button, const QColor &c)
{
    if (!isMixed(button) && button->property("color").value<QColor>() == c)
        return;  // unchanged: restyling a button is slow, so skip it
    button->setProperty("mixed", false);
    button->setProperty("color", c);
    styleColorButton(button, c);
}

void Inspector::pickColor(QPushButton *button, const QString &label, std::function<void(Item &, const QColor &)> apply, bool withAlpha)
{
    connect(button, &QPushButton::clicked, this, [this, button, label, apply, withAlpha] {
        // A transparent color starts the dialog opaque: otherwise the picked color keeps alpha 0 and stays invisible.
        QColor start = button->property("color").value<QColor>();
        if (!start.isValid() || start.alpha() == 0)
            start = QColor(Qt::white);
        const QColorDialog::ColorDialogOptions options = withAlpha ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions();
        QColor c = QColorDialog::getColor(start, this, label, options);
        if (!c.isValid())
            return;
        if (!withAlpha)
            c.setAlpha(255);
        change(label, [apply, c](Item &i) { apply(i, c); });
    });
}

void Inspector::change(const QString &label, Change c, const QString &mergeKey)
{
    emit edit(std::move(c), label, mergeKey);
}

void Inspector::showPartsFor(unsigned kinds, bool many)
{
    // Showing or hiding a field moves the ones below it, and can take the focus away: only do it when the kinds change.
    const unsigned key = kinds | (many ? 1u << 30 : 0u);
    if (key == m_shownKey)
        return;
    m_shownKey = key;
    for (const Part &p : std::as_const(m_parts)) {
        // A part shows when every selected kind has it, and it is not for several items only.
        const bool kindsFit = kinds != 0 && (p.mask & kinds) == kinds;
        const bool singleOk = !((p.mask & SingleOnly) && many);
        p.widget->setVisible(kindsFit && singleOk);
    }
}


void Inspector::setEffectiveDefaults(const Defaults &defaults)
{
    m_effective = defaults;
}

void Inspector::resetProperty(const QString &property)
{
    if (m_loading)
        return;
    change(tr("Restore default"), [property, effective = m_effective](Item &i) {
        // A per-kind default (the Defaults tab's) when there is one; else the value a new item of this kind gets.
        const QString key = defaultKey(i.kind, property);
        if (defaultPropertiesOf(i.kind).contains(property) && effective.values.contains(key)) {
            setItemPropertyValue(i, property, effective.values.value(key));
            return;
        }
        Item fresh;
        fresh.kind = i.kind;
        if (property == QLatin1String("text"))          i.text = fresh.text;
        else if (property == QLatin1String("unit"))     i.unit = fresh.unit;
        else if (property == QLatin1String("stat"))     i.binding.stat = fresh.binding.stat;
        else if (property == QLatin1String("visible"))  i.visible = fresh.visible;
        else if (property == QLatin1String("opacity"))  i.opacity = fresh.opacity;
        else if (property == QLatin1String("imageFit")) i.imageFit = fresh.imageFit;
        else setItemPropertyValue(i, property, itemPropertyValue(fresh, property));
    });
}

void Inspector::setStep(int step)
{
    for (QDoubleSpinBox *box : {m_x, m_y, m_w, m_h})
        box->setSingleStep(step);
}

void Inspector::setPlaceholder(const QString &text)
{
    m_placeholder->setText(text);
    m_placeholder->setVisible(!text.isEmpty());
}

void Inspector::setItems(const QList<ItemView> &views, const QStringList &otherIds)
{
    m_loading = true;
    m_otherIds = otherIds;
    if (views.isEmpty()) {
        showPartsFor(0, false);
        m_loading = false;
        return;
    }
    const ItemView &first = views.first();
    const Item &item = *first.item;
    const bool many = views.size() > 1;
    unsigned kinds = 0;
    for (const ItemView &v : views)
        kinds |= bit(v.item->kind);
    m_placeholder->setVisible(false);
    showPartsFor(kinds, many);

    // Each field is loaded from the first item, then marked mixed when the selected items disagree on it.
    auto differs = [&views](auto get) {
        const auto value = get(views.first());
        for (const ItemView &v : views) {
            if (!sameValue(get(v), value))
                return true;
        }
        return false;
    };
    auto unitOf = [](const ItemView &v) { return v.item->unit.isEmpty() ? v.defaultUnit : v.item->unit; };
    auto colorOf = [](const ItemView &v) { return v.item->shadowColor.isValid() ? v.item->shadowColor : QColor(0, 0, 0, 170); };
    auto alignOf = [](const Item &i) { return i.align == QLatin1String("center") ? 1 : i.align == QLatin1String("right") ? 2 : 0; };
    auto colorField = [this](QPushButton *button, const QColor &c, bool mixed) {
        if (!mixed) {
            setColor(button, c);
            return;
        }
        button->setProperty("mixed", true);
        button->setProperty("color", QColor());
        button->setText(tr("{multiple}"));
        button->setStyleSheet(QString());
    };

    m_kind->setCurrentIndex(std::max(0, m_kind->findData(static_cast<int>(item.kind))));
    m_currentId = item.id;
    setTextIfChanged(m_id, item.id);
    setTextIfChanged(m_name, item.name);
    m_x->setValue(item.rect.left());
    m_y->setValue(item.rect.top());
    m_w->setValue(item.rect.width());
    m_h->setValue(item.rect.height());
    m_fontSize->setValue(item.fontSize);
    m_min->setValue(item.min);
    m_max->setValue(item.max);
    m_decimals->setValue(item.decimals);
    m_shadowX->setValue(item.shadowOffset.x());
    m_shadowY->setValue(item.shadowOffset.y());
    m_borderWidth->setValue(item.borderWidth);
    m_radius->setValue(item.radius);
    m_startAngle->setValue(item.startAngle);
    m_sweep->setValue(item.sweep);
    m_thickness->setValue(item.thickness);
    m_opacity->setValue(qRound(item.opacity * 100));
    m_defaultUnit = first.defaultUnit;
    m_defaultUnits.clear();
    for (const ItemView &v : views)
        m_defaultUnits.insert(v.item->id, v.defaultUnit);
    // The key is what the item reads; the label is what people call it. The label is the one to read.
    m_keyName->setText(first.sensorLabel);
    m_keyName->setToolTip(item.binding.key);
    m_keyName->setVisible(!many && !first.sensorLabel.isEmpty());
    m_imageFit->setCurrentIndex(std::max(0, m_imageFit->findData(item.imageFit)));
    m_image->setToolTip(item.image);
    const QFileInfo picture(item.image);
    m_stat->setCurrentIndex(static_cast<int>(item.binding.stat));
    m_align->setCurrentIndex(alignOf(item));

    // The mixed fields. A mixed field shows {multiple} and is written only when the user changes it.
    m_x->setMixed(differs([](const ItemView &v) { return v.item->rect.left(); }));
    m_y->setMixed(differs([](const ItemView &v) { return v.item->rect.top(); }));
    m_w->setMixed(differs([](const ItemView &v) { return v.item->rect.width(); }));
    m_h->setMixed(differs([](const ItemView &v) { return v.item->rect.height(); }));
    checkMixed(m_visible, item.visible, differs([](const ItemView &v) { return v.item->visible; }));
    setTextMixed(m_key, item.binding.key, differs([](const ItemView &v) { return v.item->binding.key; }));
    comboMixed(m_stat, static_cast<int>(item.binding.stat), differs([](const ItemView &v) { return static_cast<int>(v.item->binding.stat); }));
    setTextMixed(m_text, item.text, differs([](const ItemView &v) { return v.item->text; }));
    setTextMixed(m_font, item.fontFamily, differs([](const ItemView &v) { return v.item->fontFamily; }));
    m_fontSize->setMixed(differs([](const ItemView &v) { return v.item->fontSize; }));
    checkMixed(m_bold, item.bold, differs([](const ItemView &v) { return v.item->bold; }));
    comboMixed(m_align, alignOf(item), differs([&alignOf](const ItemView &v) { return alignOf(*v.item); }));
    m_min->setMixed(differs([](const ItemView &v) { return v.item->min; }));
    m_max->setMixed(differs([](const ItemView &v) { return v.item->max; }));
    m_decimals->setMixed(differs([](const ItemView &v) { return v.item->decimals; }));
    setTextMixed(m_unit, unitOf(first), differs(unitOf));
    checkMixed(m_showUnit, item.showUnit, differs([](const ItemView &v) { return v.item->showUnit; }));
    colorField(m_color, item.color, differs([](const ItemView &v) { return v.item->color; }));
    checkMixed(m_shadow, item.shadowColor.isValid(), differs([](const ItemView &v) { return v.item->shadowColor.isValid(); }));
    colorField(m_shadowColor, colorOf(first), differs(colorOf));
    m_shadowX->setMixed(differs([](const ItemView &v) { return v.item->shadowOffset.x(); }));
    m_shadowY->setMixed(differs([](const ItemView &v) { return v.item->shadowOffset.y(); }));
    colorField(m_fill, item.fill, differs([](const ItemView &v) { return v.item->fill; }));
    colorField(m_background, item.background, differs([](const ItemView &v) { return v.item->background; }));
    checkMixed(m_track, item.background.alpha() > 0, differs([](const ItemView &v) { return v.item->background.alpha() > 0; }));
    colorField(m_border, item.border, differs([](const ItemView &v) { return v.item->border; }));
    checkMixed(m_hasBorder, item.border.isValid(), differs([](const ItemView &v) { return v.item->border.isValid(); }));
    m_borderWidth->setMixed(differs([](const ItemView &v) { return v.item->borderWidth; }));
    m_radius->setMixed(differs([](const ItemView &v) { return v.item->radius; }));
    m_startAngle->setMixed(differs([](const ItemView &v) { return v.item->startAngle; }));
    m_sweep->setMixed(differs([](const ItemView &v) { return v.item->sweep; }));
    m_thickness->setMixed(differs([](const ItemView &v) { return v.item->thickness; }));
    checkMixed(m_area, item.area, differs([](const ItemView &v) { return v.item->area; }));
    checkMixed(m_vertical, item.vertical, differs([](const ItemView &v) { return v.item->vertical; }));
    setTextMixed(m_haEntity, item.haEntity, differs([](const ItemView &v) { return v.item->haEntity; }));
    setTextMixed(m_haService, item.haService, differs([](const ItemView &v) { return v.item->haService; }));
    checkMixed(m_confirm, item.confirm, differs([](const ItemView &v) { return v.item->confirm; }));
    setTextMixed(m_image, picture.fileName() + (item.image.isEmpty() || picture.exists() ? QString() : tr(" (missing)")),
                 differs([](const ItemView &v) { return v.item->image; }));
    comboMixed(m_imageFit, std::max(0, m_imageFit->findData(item.imageFit)), differs([](const ItemView &v) { return v.item->imageFit; }));
    m_opacity->setMixed(differs([](const ItemView &v) { return qRound(v.item->opacity * 100); }));
    m_loading = false;
}
