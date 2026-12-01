// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_window.h"

#include "align.h"
#include "align_icons.h"
#include "flow_layout.h"

#include <QAction>
#include <QFrame>

#include <QActionGroup>

#include "editor_canvas.h"
#include "profile_edit.h"
#include "bundle.h"
#include "defaults.h"
#include "defaults_panel.h"
#include "layers.h"
#include "desktop_window.h"
#include "desktop_state.h"
#include "editor_inspector.h"
#include "sensor_picker.h"

#include <QAction>
#include <QPointF>

#include <algorithm>
#include <functional>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QColorDialog>
#include <QComboBox>
#include <QGroupBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QGridLayout>
#include "profile_edit.h"

#include <QHBoxLayout>
#include <QComboBox>
#include <QIntValidator>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QToolBar>
#include <QToolButton>
#include <QSpinBox>
#include <QInputDialog>
#include <QLineEdit>
#include <QTreeWidget>
#include <QGuiApplication>
#include <QIcon>
#include <QScreen>
#include <QSettings>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QToolButton>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QVBoxLayout>

namespace {

Profile defaultProfile()
{
    Profile p;
    p.name = QStringLiteral("Untitled");
    p.width = 800;
    p.height = 480;
    p.background = QColor(QStringLiteral("#101014"));
    return p;
}

// The name a person gave the item, else its id; then its kind.
QString kindLabel(const Item &item)
{
    const QString shown = item.name.isEmpty() ? item.id : item.name;
    return QStringLiteral("%1  (%2)").arg(shown, itemKindToString(item.kind));
}

// The list: a tree of groups and items. A drag moves an item, or a whole group, in the stacking order.
class LayerTree : public QTreeWidget
{
public:
    // key: the item's id, or the group's name; target: the row it was dropped on (null: below the list).
    using DropHandler = std::function<void(const QString &key, bool isGroup, QTreeWidgetItem *target, LayerDrop where)>;
    DropHandler onDrop;

protected:
    void dropEvent(QDropEvent *event) override
    {
        QTreeWidgetItem *source = currentItem();
        if (!source || !onDrop) {
            event->ignore();
            return;
        }
        const QVariant groupName = source->data(0, Qt::UserRole + 1);
        const bool isGroup = groupName.isValid();
        const QString key = isGroup ? groupName.toString() : source->data(0, Qt::UserRole).toString();
        QTreeWidgetItem *target = itemAt(event->position().toPoint());
        LayerDrop where = LayerDrop::Nowhere;
        switch (dropIndicatorPosition()) {
        case AboveItem: where = LayerDrop::Above; break;
        case BelowItem: where = LayerDrop::Below; break;
        case OnItem: where = LayerDrop::On; break;
        case OnViewport: break;
        }
        event->setDropAction(Qt::IgnoreAction);  // the editor redraws the list itself
        event->accept();
        onDrop(key, isGroup, target, where);
    }
};

}  // namespace

namespace {

// A bar button for an action: the action's icon (or its text, as TextOnly), tip and state.
QToolButton *barButton(QAction *action, Qt::ToolButtonStyle style = Qt::ToolButtonIconOnly)
{
    auto *button = new QToolButton;
    button->setDefaultAction(action);
    button->setToolButtonStyle(style);
    button->setIconSize(QSize(20, 20));
    button->setAutoRaise(true);  // flat, like the buttons of a toolbar
    return button;
}

// A thin rule between groups of buttons.
QFrame *barRule()
{
    auto *rule = new QFrame;
    rule->setFrameShape(QFrame::VLine);
    rule->setFrameShadow(QFrame::Sunken);
    rule->setFixedHeight(22);
    return rule;
}

}  // namespace

EditorWindow::EditorWindow(AppController &app, const QString &path, QWidget *parent)
    : QMainWindow(parent), m_app(app), m_feed(app.feed()), m_doc(app.feed().profile())
{
    setWindowTitle(QStringLiteral("Sensorlane editor"));
    // The icon shows in the taskbar (no desktop entry is installed yet, so the window's own icon is used).
    setWindowIcon(QIcon::fromTheme(QStringLiteral("document-edit"), QIcon::fromTheme(QStringLiteral("accessories-text-editor"))));

    // The left panel: the items (the front at the top), grouped, with a filter and its buttons.
    auto *layers = new LayerTree;
    m_layers = layers;
    m_layers->setHeaderHidden(true);
    m_layers->setRootIsDecorated(true);
    m_layers->setDragEnabled(true);
    m_layers->setAcceptDrops(true);
    m_layers->setDropIndicatorShown(true);
    m_layers->setDragDropMode(QAbstractItemView::InternalMove);
    layers->onDrop = [this](const QString &key, bool isGroup, QTreeWidgetItem *target, LayerDrop where) {
        dropLayer(key, isGroup, target, where);
    };
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Filter items"));
    auto *openAll = new QPushButton(tr("Expand all"));
    auto *closeAll = new QPushButton(tr("Collapse all"));
    m_group = new QPushButton(tr("Group…"));
    m_group->setToolTip(tr("Put the selected item in a group, or move it to another group"));
    m_ungroup = new QPushButton(tr("Ungroup"));
    m_ungroup->setToolTip(tr("Take the selected items out of their groups"));
    connect(m_filter, &QLineEdit::textChanged, this, [this] { m_layerSignature.clear(); refreshLayers(); });
    connect(openAll, &QPushButton::clicked, this, [this] { setAllGroupsOpen(true); });
    connect(closeAll, &QPushButton::clicked, this, [this] { setAllGroupsOpen(false); });
    connect(m_group, &QPushButton::clicked, this, [this] { groupSelected(); });
    connect(m_ungroup, &QPushButton::clicked, this, [this] {
        Profile next = m_doc.profile();
        for (Item &item : next.items)
            if (m_selectedIds.contains(item.id))
                item.group.clear();
        m_doc.apply(next, tr("Ungroup"));
    });
    // Two rows of buttons: the panel is narrow, and the preview takes the room.
    auto *layerButtons = new QGridLayout;
    auto *add = new QPushButton(tr("Add"));  // a push button like the others, so all five are the same size
    add->setToolTip(tr("Add an item"));
    auto *addMenu = new QMenu(add);
    addMenu->addAction(tr("Text"), this, [this] { addItem(ItemKind::Text, QString()); });
    addMenu->addAction(tr("Rectangle"), this, [this] { addItem(ItemKind::Rect, QString()); });
    addMenu->addAction(tr("Bar"), this, [this] { pickSensorForNewItem(ItemKind::Bar); });
    addMenu->addAction(tr("Gauge"), this, [this] { pickSensorForNewItem(ItemKind::Gauge); });
    addMenu->addAction(tr("Graph"), this, [this] { pickSensorForNewItem(ItemKind::Graph); });
    addMenu->addAction(tr("Button (Home Assistant)"), this, [this] { addItem(ItemKind::Button, QString()); });
    addMenu->addAction(tr("Image"), this, [this] { addItem(ItemKind::Image, QString()); });
    addMenu->addSeparator();
    addMenu->addAction(tr("Sensor item…"), this, [this] { pickSensor(); });
    add->setMenu(addMenu);
    auto *up = new QPushButton(tr("Up"));
    auto *down = new QPushButton(tr("Down"));
    up->setToolTip(tr("Move the item up in the list (towards the front)"));
    down->setToolTip(tr("Move the item down in the list (towards the back)"));
    auto *dup = new QPushButton(tr("Duplicate"));
    auto *del = new QPushButton(tr("Delete"));
    for (QPushButton *b : {add, up, down, dup, del})
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    for (int column = 0; column < 3; ++column)
        layerButtons->setColumnStretch(column, 1);  // three equal columns
    layerButtons->addWidget(add, 0, 0);
    layerButtons->addWidget(dup, 0, 1);
    layerButtons->addWidget(del, 0, 2);
    layerButtons->addWidget(up, 1, 0);
    layerButtons->addWidget(down, 1, 1);
    auto *groupRow = new QHBoxLayout;
    groupRow->addWidget(openAll);
    groupRow->addWidget(closeAll);
    auto *groupButtons = new QHBoxLayout;
    groupButtons->addWidget(m_group);
    groupButtons->addWidget(m_ungroup);
    auto *left = new QWidget;
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->addWidget(new QLabel(tr("Items (front at top)")));
    leftLayout->addWidget(m_filter);
    leftLayout->addLayout(groupRow);
    leftLayout->addWidget(m_layers, 1);
    leftLayout->addLayout(groupButtons);
    leftLayout->addLayout(layerButtons);
    connect(up, &QPushButton::clicked, this, [this] { moveSelected(+1); });
    connect(down, &QPushButton::clicked, this, [this] { moveSelected(-1); });
    connect(dup, &QPushButton::clicked, this, [this] { duplicateSelected(); });
    connect(del, &QPushButton::clicked, this, [this] { deleteSelected(); });

    m_canvas = new EditorCanvas;
    m_inspector = new Inspector;
    // The right panel has two tabs: the selected item (its properties) and the canvas. Each scrolls, so
    // a long list of properties does not resize the window.
    auto scrolled = [](QWidget *content) {
        auto *scroll = new QScrollArea;
        scroll->setWidget(content);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        return scroll;
    };
    auto *itemContent = new QWidget;
    auto *itemLayout = new QVBoxLayout(itemContent);
    itemLayout->addWidget(m_inspector);
    itemLayout->addStretch(1);
    auto *canvasContent = new QWidget;
    auto *canvasLayout = new QVBoxLayout(canvasContent);
    canvasLayout->addWidget(buildCanvasPanel());
    canvasLayout->addStretch(1);
    m_tabs = new QTabWidget;
    m_tabs->addTab(scrolled(itemContent), tr("Item"));
    m_tabs->addTab(scrolled(canvasContent), tr("Canvas"));
    // The defaults for new items, and for Apply to current panel: this profile's, then this computer's.
    m_defaults = new DefaultsPanel;
    m_defaults->onChanged = [this](const Defaults &profile, const Defaults &computer) {
        if (!(defaultsToJson(profile) == defaultsToJson(m_doc.profile().defaults))) {
            Profile next = m_doc.profile();
            next.defaults = profile;
            m_doc.apply(next, tr("Change defaults"));
        }
        if (!(defaultsToJson(computer) == defaultsToJson(m_app.computerDefaults())))
            m_app.setComputerDefaults(computer);
    };
    m_defaults->onApply = [this] { applyDefaultsToPanel(); };
    m_defaults->onApplyProperty = [this](const QString &key, const QVariant &value) { applyDefaultPropertyToPanel(key, value); };
    // The defaults tab scrolls sideways when the window is narrow: its content never runs out of the panel.
    auto *defaultsScroll = scrolled(m_defaults);
    defaultsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_tabs->addTab(defaultsScroll, tr("Defaults"));
    m_tabs->setMinimumWidth(360);  // the Defaults rows: label, value, origin and two icons
    m_tabs->setCurrentIndex(1);  // nothing selected at the start: the canvas

    m_splitter = new QSplitter;
    m_splitter->addWidget(left);
    // The canvas, with the grid bar above it: step, show grid, offset, and the arrow pad.
    // The bars are rows of buttons that wrap onto another row when the canvas is narrow: no button hides behind a menu.
    auto *canvasHolder = new QWidget;
    auto *canvasColumn = new QVBoxLayout(canvasHolder);
    canvasColumn->setContentsMargins(0, 0, 0, 0);
    canvasColumn->setSpacing(0);

    // The grid bar: step, show grid, the offset, and the arrow pad.
    auto *gridBar = new QWidget;
    auto *grid = new FlowLayout(gridBar, 4);
    m_stepBox = new QComboBox;
    m_stepBox->setEditable(true);
    for (int preset : {1, 5, 10, 20})
        m_stepBox->addItem(QString::number(preset));
    m_stepBox->setValidator(new QIntValidator(1, 1000, m_stepBox));
    m_stepBox->setInsertPolicy(QComboBox::NoInsert);
    m_stepBox->setMinimumWidth(64);
    m_stepBox->setToolTip(tr("Step and grid size in pixels: pick one, or type any whole number from 1 to 1000. 1 means no grid."));
    auto *stepNext = new QToolButton;
    stepNext->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh"), QIcon::fromTheme(QStringLiteral("go-next"))));
    stepNext->setText(QString::fromUtf8("\u21BB"));  // a symbol when no icon theme provides one
    stepNext->setToolTip(tr("Next step: 1, 5, 10, 20, then 1 again"));
    connect(stepNext, &QToolButton::clicked, this, [this] {
        static const int presets[] = {1, 5, 10, 20};
        const int current = m_doc.profile().grid.step;
        int next = presets[0];
        for (int preset : presets)
            if (preset > current) {
                next = preset;
                break;
            }
        setGridStep(next);
    });
    auto applyStep = [this] {
        bool ok = false;
        const int step = m_stepBox->currentText().toInt(&ok);
        if (ok && step >= 1 && step <= 1000 && step != m_doc.profile().grid.step)
            setGridStep(step);
    };
    connect(m_stepBox, &QComboBox::activated, this, applyStep);
    connect(m_stepBox->lineEdit(), &QLineEdit::editingFinished, this, applyStep);
    grid->addWidget(new QLabel(tr("Step")));
    grid->addWidget(m_stepBox);
    grid->addWidget(stepNext);
    grid->addWidget(barRule());
    m_showGridAction = new QAction(tr("Show grid"), this);
    m_showGridAction->setCheckable(true);
    m_showGridAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    m_showGridAction->setToolTip(tr("Show the grid over the canvas (not in the panel)."));
    connect(m_showGridAction, &QAction::toggled, this, [this](bool on) { toggleShowGrid(on); });
    grid->addWidget(barButton(m_showGridAction, Qt::ToolButtonTextOnly));
    grid->addWidget(barRule());
    grid->addWidget(new QLabel(tr("Offset")));
    m_gridOffsetX = new QSpinBox;
    m_gridOffsetX->setRange(-16384, 16384);
    m_gridOffsetX->setSuffix(tr(" px"));
    m_gridOffsetX->setToolTip(tr("Where the grid lines start, horizontally. Moving the offset moves nothing."));
    m_gridOffsetY = new QSpinBox;
    m_gridOffsetY->setRange(-16384, 16384);
    m_gridOffsetY->setSuffix(tr(" px"));
    m_gridOffsetY->setToolTip(tr("Where the grid lines start, vertically. Moving the offset moves nothing."));
    connect(m_gridOffsetX, &QSpinBox::valueChanged, this, [this] { setGridOffset(m_gridOffsetX->value(), m_gridOffsetY->value()); });
    connect(m_gridOffsetY, &QSpinBox::valueChanged, this, [this] { setGridOffset(m_gridOffsetX->value(), m_gridOffsetY->value()); });
    grid->addWidget(m_gridOffsetX);
    grid->addWidget(m_gridOffsetY);
    // Back to the grid's origin, 0 and 0 (the grid moves; no item does).
    auto *offsetReset = new QToolButton;
    offsetReset->setIcon(QIcon::fromTheme(QStringLiteral("edit-undo"), QIcon::fromTheme(QStringLiteral("document-revert"))));
    if (offsetReset->icon().isNull())
        offsetReset->setText(QString::fromUtf8("\u21BA"));  // no icon theme: a symbol instead
    offsetReset->setToolTip(tr("Reset the grid offset to 0, 0"));
    connect(offsetReset, &QToolButton::clicked, this, [this] { setGridOffset(0, 0); });
    grid->addWidget(offsetReset);
    auto *alignToSelection = new QAction(tr("Align to selection"), this);
    alignToSelection->setToolTip(tr("Puts the grid lines through the selected item's top-left corner. The item does not move."));
    connect(alignToSelection, &QAction::triggered, this, [this] { alignGridToSelection(); });
    grid->addWidget(barButton(alignToSelection, Qt::ToolButtonTextOnly));
    grid->addWidget(barRule());
    struct Arrow { const char *symbol; int dx, dy; const char *tip; };
    const Arrow arrows[] = {{"\u2190", -1, 0, "Move left (Shift: ten steps)"}, {"\u2191", 0, -1, "Move up (Shift: ten steps)"},
                            {"\u2193", 0, 1, "Move down (Shift: ten steps)"}, {"\u2192", 1, 0, "Move right (Shift: ten steps)"}};
    for (const Arrow &a : arrows) {
        auto *button = new QToolButton;
        button->setText(QString::fromUtf8(a.symbol));
        button->setToolTip(tr(a.tip));
        button->setAutoRepeat(true);
        connect(button, &QToolButton::clicked, this, [this, a] { nudgeSelected(a.dx, a.dy, 1); });
        grid->addWidget(button);
    }
    canvasColumn->addWidget(gridBar);

    // The align bar: align, distribute and size the selection, and choose what it aligns to.
    auto *alignBar = new QWidget;
    auto *align = new FlowLayout(alignBar, 4);
    struct EdgeButton { AlignIcon icon; AlignEdge edge; const char *tip; };
    const EdgeButton edges[] = {
        {AlignIcon::Left, AlignEdge::Left, "Align left edges"},
        {AlignIcon::HCenter, AlignEdge::HCenter, "Align horizontal centres"},
        {AlignIcon::Right, AlignEdge::Right, "Align right edges"},
        {AlignIcon::Top, AlignEdge::Top, "Align top edges"},
        {AlignIcon::VCenter, AlignEdge::VCenter, "Align vertical middles"},
        {AlignIcon::Bottom, AlignEdge::Bottom, "Align bottom edges"},
    };
    for (const EdgeButton &b : edges) {
        QAction *action = new QAction(alignIcon(b.icon), tr(b.tip), this);
        action->setToolTip(tr(b.tip));
        connect(action, &QAction::triggered, this, [this, edge = b.edge] { alignSelected(edge); });
        m_alignActions.append(action);
        align->addWidget(barButton(action));
    }
    align->addWidget(barRule());
    const struct { AlignIcon icon; bool horizontal; const char *tip; } distributes[] = {
        {AlignIcon::DistributeH, true, "Distribute horizontally: equal gaps between three or more items"},
        {AlignIcon::DistributeV, false, "Distribute vertically: equal gaps between three or more items"},
    };
    for (const auto &d : distributes) {
        QAction *action = new QAction(alignIcon(d.icon), tr(d.tip), this);
        action->setToolTip(tr(d.tip));
        connect(action, &QAction::triggered, this, [this, horizontal = d.horizontal] { distributeSelected(horizontal); });
        m_distributeActions.append(action);
        align->addWidget(barButton(action));
    }
    align->addWidget(barRule());
    const struct { AlignIcon icon; bool width; bool height; const char *tip; } sizes[] = {
        {AlignIcon::SameWidth, true, false, "Same width as the key item"},
        {AlignIcon::SameHeight, false, true, "Same height as the key item"},
        {AlignIcon::SameSize, true, true, "Same width and height as the key item"},
    };
    for (const auto &z : sizes) {
        QAction *action = new QAction(alignIcon(z.icon), tr(z.tip), this);
        action->setToolTip(tr(z.tip));
        connect(action, &QAction::triggered, this, [this, width = z.width, height = z.height] { matchSizeToKey(width, height); });
        m_sizeActions.append(action);
        align->addWidget(barButton(action));
    }
    align->addWidget(barRule());
    auto *references = new QActionGroup(this);
    references->setExclusive(true);
    const struct { AlignIcon icon; AlignReference reference; const char *tip; } refs[] = {
        {AlignIcon::RefSelection, AlignReference::Selection, "Align to the outer edges of the selection"},
        {AlignIcon::RefKey, AlignReference::Key, "Align to the key item: the one the selection started with"},
        {AlignIcon::RefCanvas, AlignReference::Canvas, "Align to the canvas (also with one item selected)"},
    };
    for (const auto &r : refs) {
        QAction *action = new QAction(alignIcon(r.icon), tr(r.tip), this);
        action->setToolTip(tr(r.tip));
        action->setCheckable(true);
        action->setActionGroup(references);
        connect(action, &QAction::triggered, this, [this, reference = r.reference] { setAlignReference(reference); });
        m_referenceActions.append(action);
        align->addWidget(barButton(action));
    }
    canvasColumn->addWidget(alignBar);
    canvasColumn->addWidget(m_canvas, 1);
    m_splitter->addWidget(canvasHolder);
    m_splitter->addWidget(m_tabs);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({180, 800, 300});
    setCentralWidget(m_splitter);
    m_layoutSave.setSingleShot(true);
    m_layoutSave.setInterval(400);
    connect(&m_layoutSave, &QTimer::timeout, this, [this] { saveLayout(); });
    connect(m_splitter, &QSplitter::splitterMoved, this, [this] { saveLayoutSoon(); });

    // The window size and the splitter's sizes are remembered (~/.config/sensorlane/editor.conf).
    {
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("sensorlane"), QStringLiteral("editor"));
        // The size is stored and set directly: restoring the whole geometry also restores a position, which
        // Wayland ignores, and a position that matches no screen made Qt fall back to the default size.
        const QRect screen = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->availableGeometry()
                                                              : QRect(0, 0, 1280, 800);
        // The default: room for the canvas beside both panels, and small enough for a 1080 px screen.
        QSize size(1500, 900);
        if (settings.contains(QStringLiteral("width")) && settings.contains(QStringLiteral("height")))
            size = QSize(settings.value(QStringLiteral("width")).toInt(), settings.value(QStringLiteral("height")).toInt());
        size = size.boundedTo(QSize(screen.width() * 9 / 10, screen.height() * 9 / 10));
        resize(std::max(size.width(), 800), std::max(size.height(), 560));
        m_showGrid = settings.value(QStringLiteral("showGrid"), false).toBool();
        const int reference = settings.value(QStringLiteral("alignReference"), 0).toInt();
        m_alignReference = static_cast<AlignReference>(qBound(0, reference, 2));
        m_canvas->setMargin(settings.value(QStringLiteral("canvasMargin"), 20).toInt());
        if (settings.contains(QStringLiteral("splitter")))
            m_splitter->restoreState(settings.value(QStringLiteral("splitter")).toByteArray());
    }

    connect(&m_doc, &Document::changed, this, [this] {
        if (m_editing) {
            // During a drag only the canvas follows; the lists and the inspector update at the end.
            // The picture is re-rendered with each move, not on the one-second timer, so it stays with the outline.
            m_canvas->setProfile(m_doc.profile());
            renderDraft();
            return;
        }
        onChanged();
    });
    // Several items can be selected (Ctrl or Shift click). A group row is not an item: it only opens and closes.
    m_layers->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(m_layers, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (m_syncing)
            return;
        // Only what is visible counts: a range that crosses a closed group must not select the rows hidden in it.
        QStringList ids;
        QList<QTreeWidgetItem *> hidden;
        for (QTreeWidgetItem *row : m_layers->selectedItems()) {
            if (row->data(0, Qt::UserRole).isNull())
                continue;
            if (row->parent() && !row->parent()->isExpanded()) {
                hidden << row;
                continue;
            }
            ids << row->data(0, Qt::UserRole).toString();
        }
        if (!hidden.isEmpty()) {
            m_syncing = true;
            for (QTreeWidgetItem *row : hidden)
                row->setSelected(false);
            m_syncing = false;
        }
        // Front to back, as the list shows them.
        const Profile &p = m_doc.profile();
        std::sort(ids.begin(), ids.end(), [&p](const QString &a, const QString &b) {
            auto index = [&p](const QString &id) {
                for (int i = 0; i < p.items.size(); ++i)
                    if (p.items.at(i).id == id)
                        return i;
                return -1;
            };
            return index(a) > index(b);
        });
        m_selectedIds = ids;
        m_selectedId = ids.size() == 1 ? ids.first() : QString();
        onChanged();
    });
    connect(m_layers, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int) {
        if (m_syncing || !item->data(0, Qt::UserRole).isNull())
            return;
        const QString group = item->data(0, Qt::UserRole + 1).toString();
        if (item->isExpanded())
            m_layers->collapseItem(item);
        else
            m_layers->expandItem(item);
        if (item->isExpanded())
            m_collapsed.remove(group);
        else
            m_collapsed.insert(group);
    });

    connect(m_canvas, &EditorCanvas::selectionChanged, this, [this](int index) {
        const Profile &p = m_doc.profile();
        m_selectedId = index >= 0 && index < p.items.size() ? p.items.at(index).id : QString();
        m_anchorId = m_selectedId;
        m_selectedIds = m_selectedId.isEmpty() ? QStringList() : QStringList{m_selectedId};
        onChanged();
    });
    // Ctrl or Shift click on the canvas adds the item to the selection, or removes it.
    connect(m_canvas, &EditorCanvas::selectionToggled, this, [this](int index) {
        const Profile &p = m_doc.profile();
        if (index < 0 || index >= p.items.size())
            return;
        const QString id = p.items.at(index).id;
        if (m_selectedIds.contains(id)) {
            m_selectedIds.removeAll(id);
            if (m_anchorId == id)
                m_anchorId.clear();
        } else {
            if (m_selectedIds.isEmpty())
                m_anchorId = id;  // the selection starts here: this is the key item
            m_selectedIds.append(id);
        }
        // As in the list: the single-item actions (duplicate, move up, ...) are for one selected item only.
        m_selectedId = m_selectedIds.size() == 1 ? m_selectedIds.first() : QString();
        onChanged();
    });
    connect(m_canvas, &EditorCanvas::groupPreview, this, [this](const QList<int> &indices, const QList<QRectF> &rects) {
        Profile p = m_doc.profile();
        for (int k = 0; k < indices.size() && k < rects.size(); ++k) {
            if (indices.at(k) >= 0 && indices.at(k) < p.items.size())
                p.items[indices.at(k)].rect = rects.at(k);
        }
        m_doc.preview(p);
    });
    connect(m_canvas, &EditorCanvas::editBegun, this, [this] { m_editing = true; m_doc.beginEdit(); });
    connect(m_canvas, &EditorCanvas::rectPreview, this, [this](int index, QRectF rect) {
        Profile p = m_doc.profile();
        if (index < 0 || index >= p.items.size())
            return;
        p.items[index].rect = rect;
        m_doc.preview(p);
    });
    connect(m_canvas, &EditorCanvas::editEnded, this, [this](const QString &label) {
        m_editing = false;
        const int count = m_selectedIds.size();
        m_doc.endEdit(count > 1 ? tr("%1 (%2 items)").arg(label).arg(count) : label);
    });
    connect(m_canvas, &EditorCanvas::nudged, this, [this](int dirX, int dirY, int count) { nudgeSelected(dirX, dirY, count); });

    connect(m_inspector, &Inspector::edit, this, [this](Inspector::Change change, const QString &label, const QString &mergeKey) {
        applyToSelected(change, label, mergeKey);
    });
    connect(m_inspector, &Inspector::pickSensorRequested, this, [this] { pickSensor(); });
    connect(m_inspector, &Inspector::pickEntityRequested, this, [this] { pickEntity(); });
    connect(m_inspector, &Inspector::fitValueRequested, this, [this] { fitSelectedToValue(); });

    // The canvas shows the frames of the app's one feed.
    // Each sensor tick redraws the draft (the panel keeps the saved profile).
    connect(&m_app, &AppController::frameReady, this, [this] { renderDraft(); });

    buildMenus();
    if (!path.isEmpty())
        openFile(path);  // the file becomes the panel's profile
    else
        m_doc.setPath(m_app.profilePath());
    onChanged();
}

void EditorWindow::buildMenus()
{
    auto *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"), QKeySequence::New, this, [this] { if (maybeDiscard()) newProfile(); });
    file->addAction(tr("&Open…"), QKeySequence::Open, this, [this] {
        if (!maybeDiscard())
            return;
        const QString path = QFileDialog::getOpenFileName(this, tr("Open profile"), QString(),
                                                          tr("Profiles (*.slp *.json)"));
        if (!path.isEmpty())
            openFile(path);
    });
    file->addAction(tr("&Save"), QKeySequence::Save, this, [this] { save(); });
    file->addAction(tr("Save &As…"), QKeySequence::SaveAs, this, [this] { saveAs(); });
    m_revertAction = file->addAction(tr("&Revert to saved"), this, [this] { revertToSaved(); });
    m_revertAction->setToolTip(tr("Discard the changes since the last save and reload the file"));
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, [this] { close(); });

    auto *edit = menuBar()->addMenu(tr("&Edit"));
    QAction *undo = m_doc.undoStack()->createUndoAction(this, tr("&Undo"));
    undo->setShortcut(QKeySequence::Undo);
    QAction *redo = m_doc.undoStack()->createRedoAction(this, tr("&Redo"));
    redo->setShortcuts({QKeySequence::Redo, QKeySequence(QStringLiteral("Ctrl+Y"))});
    edit->addAction(undo);
    edit->addAction(redo);
    edit->addSeparator();
    edit->addAction(tr("Duplicate"), QKeySequence(QStringLiteral("Ctrl+D")), this, [this] { duplicateSelected(); });
    edit->addAction(tr("Delete"), QKeySequence::Delete, this, [this] { deleteSelected(); });
    edit->addAction(tr("Fit all text widths"), this, [this] { fitAllTextWidths(); });
    edit->addAction(tr("Bring forward"), QKeySequence(QStringLiteral("Ctrl+]")), this, [this] { moveSelected(+1); });
    edit->addAction(tr("Send backward"), QKeySequence(QStringLiteral("Ctrl+[")), this, [this] { moveSelected(-1); });

    auto *view = menuBar()->addMenu(tr("&View"));
    view->addAction(m_showGridAction);
    auto *insert = menuBar()->addMenu(tr("&Insert"));
    insert->addAction(tr("Text"), this, [this] { addItem(ItemKind::Text, QString()); });
    insert->addAction(tr("Rectangle"), this, [this] { addItem(ItemKind::Rect, QString()); });
    insert->addAction(tr("Sensor item…"), QKeySequence(QStringLiteral("Ctrl+I")), this, [this] { pickSensor(); });
    insert->addAction(tr("Button (Home Assistant)"), this, [this] { addItem(ItemKind::Button, QString()); });
    insert->addAction(tr("Image"), this, [this] { addItem(ItemKind::Image, QString()); });
}

void EditorWindow::revertToSaved()
{
    // Back to the file as last saved: every change since then goes, in one step (not many undos).
    if (m_doc.path().isEmpty() || !m_doc.isDirty())
        return;
    const auto answer = QMessageBox::question(this, tr("Revert to saved"),
                                              tr("Discard all changes since the last save and reload the file? This cannot be undone."),
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    m_selectedId.clear();
    m_selectedIds.clear();
    m_anchorId.clear();
    openFile(m_doc.path());  // loads the file, clears the undo history, and marks it clean
}

bool EditorWindow::maybeDiscard()
{
    if (!m_doc.isDirty())
        return true;
    const auto answer = QMessageBox::question(this, tr("Unsaved changes"), tr("Save the changes to this profile first?"),
                                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save)
        return save();
    return answer == QMessageBox::Discard;
}

void EditorWindow::newProfile()
{
    m_doc.setPath(QString());
    m_doc.apply(defaultProfile(), tr("New profile"));
    m_doc.undoStack()->clear();
    m_doc.markSaved();
    m_selectedId.clear();
    onChanged();
}

bool EditorWindow::openFile(const QString &path)
{
    Profile loaded;
    QStringList errors;
    if (!loadProfile(path, loaded, errors)) {
        QMessageBox::warning(this, tr("Cannot open profile"), errors.join(QLatin1Char('\n')));
        return false;
    }
    m_doc.setPath(path);
    m_doc.preview(loaded);
    m_doc.undoStack()->clear();
    m_doc.markSaved();
    m_selectedId.clear();
    onChanged();
    return true;
}

bool EditorWindow::save()
{
    if (m_doc.path().isEmpty())
        return saveAs();
    QString error;
    if (!saveProfile(m_doc.path(), m_doc.profile(), error)) {
        QMessageBox::warning(this, tr("Cannot save"), error);
        return false;
    }
    m_doc.markSaved();
    m_app.setProfile(m_doc.profile(), m_doc.path());  // saving reloads the panel
    updateTitle();
    return true;
}

bool EditorWindow::saveAs()
{
    // A new profile is saved as a bundle (.slp): the profile and its pictures in one file. A plain .json
    // profile (pictures beside it) is kept when that is what the file already is or what is typed.
    QString path = QFileDialog::getSaveFileName(this, tr("Save profile"), m_doc.path().isEmpty() ? QStringLiteral("profile.slp") : m_doc.path(),
                                                tr("Profile bundle (*.slp);;Plain profile (*.json)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive) && !path.endsWith(QLatin1String(".slp"), Qt::CaseInsensitive))
        path += QLatin1String(".slp");
    m_doc.setPath(path);
    return save();
}

EditorWindow::~EditorWindow()
{
    // The child fields lose focus as they are destroyed: that must not apply an edit to a document already gone.
    m_closing = true;
    m_feed.unwatch(this);  // the draft's sensors are no longer read for this window
}

void EditorWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    saveLayoutSoon();
}

void EditorWindow::moveEvent(QMoveEvent *event)
{
    QMainWindow::moveEvent(event);
    saveLayoutSoon();
}

void EditorWindow::saveLayoutSoon()
{
    m_layoutSave.start();
}

void EditorWindow::saveLayout()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("sensorlane"), QStringLiteral("editor"));
    settings.setValue(QStringLiteral("showGrid"), m_showGrid);
    settings.setValue(QStringLiteral("width"), width());
    settings.setValue(QStringLiteral("height"), height());
    settings.setValue(QStringLiteral("splitter"), m_splitter->saveState());
}

void EditorWindow::closeEvent(QCloseEvent *event)
{
    // A field still being typed in is committed first, while the document exists.
    m_canvas->setFocus();
    QCoreApplication::processEvents();
    if (!maybeDiscard()) {
        event->ignore();
        return;
    }
    saveLayout();
    event->accept();
}

int EditorWindow::selectedIndex() const
{
    const Profile &p = m_doc.profile();
    for (int i = 0; i < p.items.size(); ++i) {
        if (p.items.at(i).id == m_selectedId)
            return i;
    }
    return -1;
}

QWidget *EditorWindow::buildCanvasPanel()
{
    // The same look as the item inspector: a title, then labels above full-width controls.
    auto *box = new QWidget;
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);  // each part sets its own space above it
    layout->addWidget(editorGroupTitle(tr("Canvas"), box));

    m_profileName = new QLineEdit;
    m_canvasWidth = new QSpinBox;
    m_canvasWidth->setRange(1, 16384);
    m_canvasWidth->setSuffix(tr(" px"));
    m_canvasHeight = new QSpinBox;
    m_canvasHeight->setRange(1, 16384);
    m_canvasHeight->setSuffix(tr(" px"));
    m_background = new QPushButton;
    m_background->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_background->setMinimumHeight(28);
    m_backgroundImage = new QLineEdit;
    m_backgroundImage->setPlaceholderText(tr("no picture"));
    m_backgroundImage->setReadOnly(true);
    auto *browse = new QPushButton;
    browse->setIcon(QIcon::fromTheme(QStringLiteral("document-open"), style()->standardIcon(QStyle::SP_DialogOpenButton)));
    browse->setToolTip(tr("Choose a picture"));
    auto *clear = new QPushButton;
    clear->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear"), style()->standardIcon(QStyle::SP_DialogResetButton)));
    clear->setToolTip(tr("Remove the picture"));
    auto *pictureRow = new QWidget;
    auto *pictureLayout = new QHBoxLayout(pictureRow);
    pictureLayout->setContentsMargins(0, 0, 0, 0);
    pictureLayout->setSpacing(6);
    pictureLayout->addWidget(m_backgroundImage, 1);
    pictureLayout->addWidget(browse);
    pictureLayout->addWidget(clear);
    m_backgroundFit = new QComboBox;
    m_backgroundFit->addItem(tr("cover (fill, cropped)"), QStringLiteral("cover"));
    m_backgroundFit->addItem(tr("contain (whole picture)"), QStringLiteral("contain"));
    m_backgroundFit->addItem(tr("stretch"), QStringLiteral("stretch"));
    m_backgroundOpacity = new QSpinBox;
    m_backgroundOpacity->setRange(0, 100);
    m_backgroundOpacity->setSuffix(tr(" %"));

    layout->addWidget(editorField(tr("Name"), m_profileName, box));
    layout->addWidget(editorRow({editorField(tr("Width"), m_canvasWidth, box), editorField(tr("Height"), m_canvasHeight, box)}, box));
    m_canvasMargin = new QSpinBox;
    m_canvasMargin->setRange(0, 200);
    m_canvasMargin->setSuffix(tr(" px"));
    m_canvasMargin->setToolTip(tr("Empty space around the preview, so its edges stand clear of the panels around it. Editor setting only."));
    // The saved value is shown when the box is made (before its change handler is connected, so nothing is written back).
    {
        QSettings saved(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("sensorlane"), QStringLiteral("editor"));
        m_canvasMargin->setValue(saved.value(QStringLiteral("canvasMargin"), 20).toInt());
    }
    m_marginReset = restoreButton(tr("Restore 20 px"));
    layout->addWidget(editorField(tr("Margin around the preview"), withRestore(m_canvasMargin, m_marginReset, tr("Restore 20 px")), box));
    connect(m_marginReset, &QPushButton::clicked, this, [this] { m_canvasMargin->setValue(20); });
    connect(m_canvasMargin, &QSpinBox::valueChanged, this, [this](int v) {
        m_canvas->setMargin(v);
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("sensorlane"), QStringLiteral("editor"));
        settings.setValue(QStringLiteral("canvasMargin"), v);
    });
    m_backgroundReset = restoreButton(tr("Restore black"));
    layout->addWidget(editorField(tr("Background"), withRestore(m_background, m_backgroundReset, tr("Restore black")), box));
    connect(m_backgroundReset, &QPushButton::clicked, this, [this] {
        changeProfile([](Profile &p) { p.background = QColor(Qt::black); }, tr("Background color"));
    });
    layout->addWidget(editorField(tr("Picture"), pictureRow, box));
    layout->addWidget(editorField(tr("Fit"), m_backgroundFit, box));
    m_backgroundOpacityReset = restoreButton(tr("Restore 100 %"));
    layout->addWidget(editorField(tr("Picture opacity"), withRestore(m_backgroundOpacity, m_backgroundOpacityReset, tr("Restore 100 %")),
                                  box, tr("0 % hides the picture; the background colour stays.")));
    connect(m_backgroundOpacityReset, &QPushButton::clicked, this, [this] {
        changeProfile([](Profile &p) { p.backgroundOpacity = 1.0; }, tr("Picture opacity"));
    });
    // The same spacing as the item inspector: 10 px below the heading, 20 px between fields.
    for (int i = 1; i < layout->count(); ++i)
        setTopGap(layout->itemAt(i)->widget(), i == 1 ? 10 : 20);

    connect(m_profileName, &QLineEdit::editingFinished, this, [this] {
        if (!m_loadingPanel) changeProfile([n = m_profileName->text()](Profile &p) { p.name = n; }, tr("Rename"));
    });
    connect(m_canvasWidth, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_loadingPanel) changeProfile([v](Profile &p) { p.width = v; }, tr("Canvas width"), QStringLiteral("canvasWidth"));
    });
    connect(m_canvasHeight, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_loadingPanel) changeProfile([v](Profile &p) { p.height = v; }, tr("Canvas height"), QStringLiteral("canvasHeight"));
    });
    connect(m_background, &QPushButton::clicked, this, [this] { pickBackgroundColor(); });
    connect(browse, &QPushButton::clicked, this, [this] { pickBackgroundImage(); });
    connect(clear, &QPushButton::clicked, this, [this] {
        changeProfile([](Profile &p) { p.backgroundImage.clear(); }, tr("Remove picture"));
    });
    connect(m_backgroundOpacity, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_loadingPanel)
            changeProfile([v](Profile &p) { p.backgroundOpacity = v / 100.0; }, tr("Picture opacity"));
    });
    connect(m_backgroundFit, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_loadingPanel) return;
        const QString fit = m_backgroundFit->itemData(idx).toString();
        changeProfile([fit](Profile &p) { p.backgroundFit = fit; }, tr("Picture fit"));
    });
    return box;
}

void EditorWindow::refreshCanvasPanel()
{
    m_loadingPanel = true;
    const Profile &p = m_doc.profile();
    if (m_profileName->text() != p.name)
        m_profileName->setText(p.name);
    m_canvasWidth->setValue(p.width);
    m_canvasHeight->setValue(p.height);
    styleColorButton(m_background, p.background);  // the same look as the other color buttons
    const QString shown = pictureLabel(p.backgroundImage);
    if (m_backgroundImage->text() != shown)
        m_backgroundImage->setText(shown);
    m_backgroundFit->setCurrentIndex(std::max(0, m_backgroundFit->findData(p.backgroundFit)));
    m_backgroundOpacity->setValue(qRound(p.backgroundOpacity * 100));
    m_loadingPanel = false;
}

void EditorWindow::changeProfile(const std::function<void(Profile &)> &change, const QString &label, const QString &mergeKey)
{
    Profile next = m_doc.profile();
    change(next);
    m_doc.apply(next, label, mergeKey);
}

void EditorWindow::pickBackgroundImage()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a picture"), QString(),
                                                      tr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
    if (path.isEmpty())
        return;
    changeProfile([path](Profile &p) { p.backgroundImage = path; }, tr("Picture"));
}

void EditorWindow::pickBackgroundColor()
{
    // The alpha channel is on: a transparent background shows what is behind the panel.
    const QColor c = QColorDialog::getColor(m_doc.profile().background, this, tr("Background"), QColorDialog::ShowAlphaChannel);
    if (!c.isValid())
        return;
    changeProfile([c](Profile &p) { p.background = c; }, tr("Background color"));
}

void EditorWindow::onChanged()
{
    refreshCanvasPanel();
    m_canvas->setProfile(m_doc.profile());
    renderDraft();
    refreshGridBar();
    // The selection follows the id, so it survives undo, redo and reordering.
    const int index = selectedIndex();
    if (index < 0)
        m_selectedId.clear();
    // The canvas outlines every selected item; its handles belong to one of them.
    QList<int> indices;
    for (int i = 0; i < m_doc.profile().items.size(); ++i) {
        if (m_selectedIds.contains(m_doc.profile().items.at(i).id))
            indices.append(i);
    }
    // The key item is the canvas's primary: outlined solid, and its handles when it is the only one.
    int primaryIndex = index;
    if (index < 0) {
        const QString key = keyId();
        for (int i = 0; i < m_doc.profile().items.size(); ++i) {
            if (m_doc.profile().items.at(i).id == key)
                primaryIndex = i;
        }
    }
    m_canvas->setSelection(indices, primaryIndex);
    updateAlignBar();
    refreshLayers();
    m_defaults->setDefaults(m_doc.profile().defaults, m_app.computerDefaults());
    // The Item tab shows every selected item: one item in full, or several, sharing the fields they have.
    QList<Inspector::ItemView> views;
    QStringList others;
    for (const Item &item : m_doc.profile().items) {
        if (!m_selectedIds.contains(item.id)) {
            others << item.id;
            continue;
        }
        Inspector::ItemView view;
        view.item = &item;
        if (item.binding.isSet()) {
            // The sensor's own unit is what the Unit field shows when no override is set.
            const SensorInfo info = m_feed.hub().info(item.binding.key);
            view.defaultUnit = info.unit;
            if (!info.key.isEmpty())
                view.sensorLabel = info.group.isEmpty() ? info.name : QStringLiteral("%1 · %2").arg(info.group, info.name);
        }
        views.append(view);
    }
    m_inspector->setEffectiveDefaults(effectiveDefaults(m_doc.profile().defaults, m_app.computerDefaults()));
    m_inspector->setItems(views, others);
    // Selecting an item shows its properties; clearing the selection shows the canvas. Between those, the tab is the user's.
    const bool anySelected = !m_selectedIds.isEmpty();
    if (anySelected != m_hadSelection) {
        m_hadSelection = anySelected;
        m_tabs->setCurrentIndex(m_hadSelection ? 0 : 1);
    }
    m_inspector->setPlaceholder(views.isEmpty()
        ? tr("No item selected.\n\nClick an item in the list or on the canvas to edit its properties. Ctrl or Shift click selects several.")
        : QString());
    updateTitle();
}

void EditorWindow::refreshLayers()
{
    const Profile &p = m_doc.profile();
    // The list is rebuilt only when its items or groups change: a rebuild takes the focus and moves the scroll.
    QStringList signature;
    for (int i = p.items.size() - 1; i >= 0; --i)
        signature << p.items.at(i).id + QLatin1Char('\x1f') + p.items.at(i).group + QLatin1Char('\x1f') + kindLabel(p.items.at(i))
                  + QLatin1Char('\x1f') + m_filter->text();
    if (signature != m_layerSignature) {
        m_layerSignature = signature;
        rebuildLayers();
    }
    m_syncing = true;
    // The list shows the selection: every selected item is selected in the list.
    QTreeWidgetItem *first = nullptr;
    QTreeWidgetItemIterator it(m_layers);
    while (*it) {
        QTreeWidgetItem *row = *it;
        const bool wanted = !row->data(0, Qt::UserRole).isNull() && m_selectedIds.contains(row->data(0, Qt::UserRole).toString());
        if (row->isSelected() != wanted)
            row->setSelected(wanted);
        if (wanted && !first)
            first = row;
        ++it;
    }
    // The current row moves without changing the selection: a plain setCurrentItem would select only that row.
    if (first && m_layers->currentItem() != first)
        m_layers->setCurrentItem(first, 0, QItemSelectionModel::NoUpdate);
    m_syncing = false;
    m_group->setEnabled(!m_selectedIds.isEmpty());
    bool anyGrouped = false;
    for (const Item &item : p.items)
        anyGrouped = anyGrouped || (m_selectedIds.contains(item.id) && !item.group.isEmpty());
    m_ungroup->setEnabled(anyGrouped);
}

void EditorWindow::rebuildLayers()
{
    const Profile &p = m_doc.profile();
    const QString filter = m_filter->text().trimmed();
    QHash<QString, const Item *> byId;
    for (const Item &item : p.items)
        byId.insert(item.id, &item);
    auto matches = [&filter](const Item &item) {
        return filter.isEmpty() || kindLabel(item).contains(filter, Qt::CaseInsensitive)
               || item.group.contains(filter, Qt::CaseInsensitive) || item.id.contains(filter, Qt::CaseInsensitive);
    };
    auto itemRow = [](const Item &item) {
        auto *row = new QTreeWidgetItem(QStringList{kindLabel(item)});
        row->setData(0, Qt::UserRole, item.id);
        row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        return row;
    };
    m_syncing = true;
    m_layers->clear();
    for (const LayerBlock &block : layerBlocks(p)) {
        if (block.group.isEmpty()) {
            const Item *item = byId.value(block.ids.first());
            if (item && matches(*item))
                m_layers->addTopLevelItem(itemRow(*item));
            continue;
        }
        QTreeWidgetItem *group = nullptr;
        for (const QString &id : block.ids) {
            const Item *item = byId.value(id);
            if (!item || !matches(*item))
                continue;
            if (!group) {
                group = new QTreeWidgetItem(QStringList{block.group});
                group->setData(0, Qt::UserRole + 1, block.group);
                group->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
                QFont bold = group->font(0);
                bold.setBold(true);
                group->setFont(0, bold);
                m_layers->addTopLevelItem(group);
            }
            group->addChild(itemRow(*item));
        }
        if (group) {
            // Open unless closed, and open while a filter shows their items.
            group->setExpanded(!m_collapsed.contains(block.group) || !filter.isEmpty());
            group->setText(0, QStringLiteral("%1  (%2)").arg(block.group).arg(group->childCount()));
        }
    }
    m_syncing = false;
}

// A drop on the list: the item or group moves in the stacking order, as one undo step. Not while a filter
// is shown (the list then shows only some items, and a move would be ambiguous).
void EditorWindow::dropLayer(const QString &key, bool isGroup, QTreeWidgetItem *target, LayerDrop where)
{
    if (!m_filter->text().trimmed().isEmpty())
        return;
    QString targetKey;
    bool targetIsGroup = false;
    DropPos pos = DropPos::End;
    if (target && where != LayerDrop::Nowhere) {
        const QVariant groupName = target->data(0, Qt::UserRole + 1);
        targetIsGroup = groupName.isValid();
        targetKey = targetIsGroup ? groupName.toString() : target->data(0, Qt::UserRole).toString();
        switch (where) {
        case LayerDrop::Above: pos = DropPos::Above; break;
        case LayerDrop::On: pos = DropPos::On; break;
        default: pos = DropPos::Below; break;
        }
    }
    // A selection of several items moves together: each goes next to the one before it, keeping their order.
    QStringList keys{key};
    if (!isGroup && m_selectedIds.size() > 1 && m_selectedIds.contains(key))
        keys = m_selectedIds;  // front to back
    // Later, not inside the drop: the list is rebuilt, and the drag has to finish first.
    QTimer::singleShot(0, this, [this, keys, isGroup, targetKey, targetIsGroup, pos] {
        Profile next = m_doc.profile();
        QString anchor = targetKey;
        bool anchorIsGroup = targetIsGroup;
        DropPos where = pos;
        bool moved = false;
        for (const QString &k : keys) {
            if (!moveLayer(next, k, isGroup, anchor, anchorIsGroup, where))
                continue;
            moved = true;
            if (where == DropPos::End)
                continue;
            if (where == DropPos::Above)
                continue;  // each goes above the same target: the order is kept
            if (where == DropPos::On && anchorIsGroup)
                continue;  // each joins the group, at its end, in order
            anchor = k;  // the next goes below this one
            anchorIsGroup = false;
            where = DropPos::Below;
        }
        if (moved)
            m_doc.apply(next, tr("Move"));
    });
}

void EditorWindow::setAllGroupsOpen(bool open)
{
    const Profile &p = m_doc.profile();
    m_collapsed.clear();
    if (!open)
        for (const Item &item : p.items)
            if (!item.group.isEmpty())
                m_collapsed.insert(item.group);
    for (int r = 0; r < m_layers->topLevelItemCount(); ++r) {
        QTreeWidgetItem *row = m_layers->topLevelItem(r);
        if (row->data(0, Qt::UserRole).isNull())
            row->setExpanded(open);
    }
}

void EditorWindow::applyDefaultsToPanel()
{
    Profile next = m_doc.profile();
    const int changed = applyDefaultsToItems(next, next.defaults, m_app.computerDefaults());
    if (changed == 0) {
        QMessageBox::information(this, tr("Apply to current panel"), tr("Every item already has these defaults."));
        return;
    }
    const auto answer = QMessageBox::question(
        this, tr("Apply to current panel"),
        tr("Write the defaults to every item? This overwrites %1 value(s): text shadows, decimal places of sensor items "
           "and bar colors. Undo takes it back.").arg(changed));
    if (answer == QMessageBox::Yes)
        m_doc.apply(next, tr("Apply defaults"));
}

void EditorWindow::applyDefaultPropertyToPanel(const QString &key, const QVariant &value)
{
    // "text.fontSize": the kind is before the dot, the property after it.
    bool known = false;
    const ItemKind kind = itemKindFromString(key.section(QLatin1Char('.'), 0, 0), &known);
    const QString property = key.section(QLatin1Char('.'), 1);
    if (!known)
        return;
    Profile next = m_doc.profile();
    int changed = 0;
    for (Item &item : next.items) {
        if (item.kind != kind || itemPropertyValue(item, property) == value)
            continue;
        setItemPropertyValue(item, property, value);
        ++changed;
    }
    if (changed == 0) {
        QMessageBox::information(this, tr("Apply to all"), tr("Every %1 already has this value.").arg(itemKindToString(kind)));
        return;
    }
    const auto answer = QMessageBox::question(
        this, tr("Apply to all"),
        tr("Set %1 on %2 %3 item(s)? Undo takes it back.").arg(property, QString::number(changed), itemKindToString(kind)));
    if (answer == QMessageBox::Yes)
        m_doc.apply(next, tr("Apply %1").arg(property));
}

void EditorWindow::fitAllTextWidths()
{
    // One undo step. A text item's unit is its override, or the sensor's unit when it has none.
    Profile next = m_doc.profile();
    bool changed = false;
    for (Item &item : next.items) {
        if (item.kind != ItemKind::Text)
            continue;
        const QString unit = item.showUnit && item.binding.isSet()
                                 ? (item.unit.isEmpty() ? m_feed.hub().info(item.binding.key).unit : item.unit)
                                 : item.unit;
        const double width = fitTextWidth(item, unit);
        if (item.rect.width() != width) {
            item.rect.setWidth(width);
            changed = true;
        }
    }
    if (changed)
        m_doc.apply(next, tr("Fit all text widths"));
}

void EditorWindow::groupSelected()
{
    if (m_selectedIds.isEmpty())
        return;
    const Profile &p = m_doc.profile();
    // The groups already in use are offered, so the same name is typed the same way each time.
    QStringList existing;
    for (const Item &item : p.items)
        if (!item.group.isEmpty() && !existing.contains(item.group))
            existing << item.group;
    bool ok = false;
    const QString name = QInputDialog::getItem(this, tr("Group"),
                                               tr("Group name (a new name makes a new group):"),
                                               existing, -1, true, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    m_collapsed.remove(name);  // the group opens to show its items
    Profile next = p;
    for (Item &item : next.items)
        if (m_selectedIds.contains(item.id))
            item.group = name;
    m_doc.apply(next, tr("Group"));
}

void EditorWindow::selectId(const QString &id)
{
    m_selectedId = id;
    m_anchorId = id;
    m_selectedIds = id.isEmpty() ? QStringList() : QStringList{id};
    onChanged();
}

void EditorWindow::renderDraft()
{
    // The draft may use sensors the saved profile does not: the feed reads them while the editor is open.
    m_feed.watch(this, m_doc.profile().keys());
    showFrame(m_feed.renderWith(m_doc.profile()));
}

void EditorWindow::showFrame(const QImage &frame)
{
    m_canvas->setFrame(frame);
}

void EditorWindow::updateTitle()
{
    const QString name = m_doc.path().isEmpty() ? tr("Untitled") : QFileInfo(m_doc.path()).fileName();
    setWindowTitle(QStringLiteral("%1%2 — Sensorlane editor").arg(name, m_doc.isDirty() ? QStringLiteral(" *") : QString()));
    if (m_revertAction)
        m_revertAction->setEnabled(m_doc.isDirty() && !m_doc.path().isEmpty());
}

QString EditorWindow::keyId() const
{
    return m_selectedIds.contains(m_anchorId) ? m_anchorId : m_selectedIds.value(0);
}

void EditorWindow::matchSizeToKey(bool width, bool height)
{
    // The other selected items take the key item's size (the one the selection started with).
    const QString key = keyId();
    QRectF size;
    bool found = false;
    for (const Item &item : m_doc.profile().items) {
        if (item.id == key) {
            size = item.rect;
            found = true;
        }
    }
    if (!found)
        return;
    const QString label = width && height ? tr("Same size") : width ? tr("Same width") : tr("Same height");
    applyToSelected([key, size, width, height](Item &i) {
        if (i.id == key)
            return;
        if (width)
            i.rect.setWidth(size.width());
        if (height)
            i.rect.setHeight(size.height());
    }, label);
}

void EditorWindow::updateAlignBar()
{
    const int count = m_selectedIds.size();
    for (QAction *action : std::as_const(m_sizeActions))
        action->setEnabled(count >= 2);
    const bool canvasReference = m_alignReference == AlignReference::Canvas;
    for (QAction *action : std::as_const(m_alignActions))
        action->setEnabled(count >= 2 || (canvasReference && count >= 1));
    for (QAction *action : std::as_const(m_distributeActions))
        action->setEnabled(count >= 3);
    m_referenceActions.at(int(m_alignReference))->setChecked(true);
}

void EditorWindow::setAlignReference(AlignReference reference)
{
    m_alignReference = reference;
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("sensorlane"), QStringLiteral("editor"));
    settings.setValue(QStringLiteral("alignReference"), int(reference));
    updateAlignBar();
}

void EditorWindow::alignSelected(AlignEdge edge)
{
    // The target is one rectangle: the selection's outer edges, the key item, or the canvas.
    const Profile &p = m_doc.profile();
    const QString key = keyId();
    const bool byKey = m_alignReference == AlignReference::Key;
    QRectF target;
    if (m_alignReference == AlignReference::Canvas) {
        target = QRectF(0, 0, p.width, p.height);
    } else if (byKey) {
        for (const Item &item : p.items) {
            if (item.id == key)
                target = item.rect;
        }
    } else {
        bool first = true;
        for (const Item &item : p.items) {
            if (!m_selectedIds.contains(item.id))
                continue;
            target = first ? item.rect : target.united(item.rect);
            first = false;
        }
    }
    QString label;
    switch (edge) {
    case AlignEdge::Left:    label = tr("Align left edges"); break;
    case AlignEdge::HCenter: label = tr("Align horizontal centres"); break;
    case AlignEdge::Right:   label = tr("Align right edges"); break;
    case AlignEdge::Top:     label = tr("Align top edges"); break;
    case AlignEdge::VCenter: label = tr("Align vertical middles"); break;
    case AlignEdge::Bottom:  label = tr("Align bottom edges"); break;
    }
    // One undo step for all of them. The key item stays where it is when the others line up with it.
    applyToSelected([edge, target, key, byKey](Item &i) {
        if (byKey && i.id == key)
            return;
        i.rect = alignRect(i.rect, edge, target);
    }, label);
}

void EditorWindow::fitSelectedToValue()
{
    // Each selected text item gets the width of the text it shows now, as the canvas draws it.
    QHash<QString, double> widths;
    for (const Item &item : m_doc.profile().items) {
        if (m_selectedIds.contains(item.id))
            widths.insert(item.id, fitValueWidth(item, formatValue(item, m_feed.hub())));
    }
    applyToSelected([widths](Item &i) {
        if (widths.contains(i.id))
            i.rect.setWidth(widths.value(i.id));
    }, tr("Fit to value"));
}

void EditorWindow::distributeSelected(bool horizontal)
{
    QList<QPair<QString, QRectF>> items;
    for (const Item &item : m_doc.profile().items) {
        if (m_selectedIds.contains(item.id))
            items.append(qMakePair(item.id, item.rect));
    }
    const QHash<QString, QRectF> placed = distributeRects(items, horizontal);
    applyToSelected([placed](Item &i) {
        if (placed.contains(i.id))
            i.rect = placed.value(i.id);
    }, horizontal ? tr("Distribute horizontally") : tr("Distribute vertically"));
}

void EditorWindow::applyToSelected(const std::function<void(Item &)> &change, const QString &label, const QString &mergeKey)
{
    // One change, applied to every selected item, is one undo step ("Undo <label>", with the count if several).
    if (m_closing || m_selectedIds.isEmpty())
        return;
    Profile next = m_doc.profile();
    for (Item &item : next.items) {
        if (!m_selectedIds.contains(item.id))
            continue;
        const QString oldId = item.id;
        change(item);
        // A rename keeps the item selected: the selection follows the id.
        if (item.id != oldId) {
            for (QString &id : m_selectedIds) {
                if (id == oldId)
                    id = item.id;
            }
            if (m_selectedId == oldId)
                m_selectedId = item.id;
        }
    }
    const int count = m_selectedIds.size();
    const QString text = count > 1 ? tr("%1 (%2 items)").arg(label).arg(count) : label;
    // Separate selections never merge into one undo step: the key carries the selected ids.
    QStringList ids = m_selectedIds;
    ids.sort();
    m_doc.apply(next, text, mergeKey.isEmpty() ? QString() : mergeKey + QLatin1Char(':') + ids.join(QLatin1Char(',')));
}

void EditorWindow::addItem(ItemKind kind, const QString &key)
{
    Profile next = m_doc.profile();
    const QPointF centre(next.width / 4.0, next.height / 4.0);
    Item item = newItem(kind, key, centre);
    applyDefaultsToNewItem(item, effectiveDefaults(m_doc.profile().defaults, m_app.computerDefaults()));
    item.id = uniqueItemId(next, itemKindToString(kind));
    next.items.append(item);
    m_doc.apply(next, tr("Add %1").arg(itemKindToString(kind)));
    selectId(item.id);
}

void EditorWindow::duplicateSelected()
{
    const int index = selectedIndex();
    if (index < 0)
        return;
    Profile next = m_doc.profile();
    Item copy = next.items.at(index);
    copy.id = uniqueItemId(next, copy.id + QStringLiteral("-copy"));
    copy.rect.translate(20, 20);
    next.items.insert(index + 1, copy);
    m_doc.apply(next, tr("Duplicate"));
    selectId(copy.id);
}

void EditorWindow::deleteSelected()
{
    if (m_selectedIds.isEmpty())
        return;
    Profile next = m_doc.profile();
    for (int i = next.items.size() - 1; i >= 0; --i)
        if (m_selectedIds.contains(next.items.at(i).id))
            next.items.removeAt(i);
    m_doc.apply(next, tr("Delete"));
    selectId(QString());
}

void EditorWindow::moveSelected(int delta)
{
    const int index = selectedIndex();
    const int target = index + delta;
    if (index < 0 || target < 0 || target >= m_doc.profile().items.size())
        return;
    Profile next = m_doc.profile();
    next.items.swapItemsAt(index, target);
    m_doc.apply(next, delta > 0 ? tr("Bring forward") : tr("Send backward"));
    onChanged();
}

void EditorWindow::pickEntity()
{
    if (m_feed.hub().catalogue().isEmpty())
        m_feed.hub().discover();
    // Only the Home Assistant entities, as the picker lists keys; the entity is the key without "ha/".
    QList<SensorInfo> entities;
    for (const SensorInfo &info : m_feed.hub().catalogue()) {
        if (info.key.startsWith(QLatin1String("ha/")))
            entities.append(info);
    }
    SensorPicker picker(nullptr, entities, false, this);
    const int current = selectedIndex();
    if (current >= 0 && !m_doc.profile().items.at(current).haEntity.isEmpty())
        picker.selectKey(QStringLiteral("ha/") + m_doc.profile().items.at(current).haEntity);
    if (picker.exec() != QDialog::Accepted || picker.key().isEmpty())
        return;
    const QString entity = picker.key().mid(3);
    const QString domain = entity.section(QLatin1Char('.'), 0, 0);
    applyToSelected([entity, domain](Item &i) {
        i.haEntity = entity;
        if (i.haService.isEmpty())
            i.haService = domain + QStringLiteral(".toggle");  // a sensible default: most entities toggle
    }, tr("Entity"));
}

void EditorWindow::nudgeSelected(int dirX, int dirY, int count)
{
    // Every selected item moves together, as one undo step. The grid decides where a press lands.
    if (m_selectedIds.isEmpty())
        return;
    Profile next = m_doc.profile();
    for (Item &item : next.items)
        if (m_selectedIds.contains(item.id))
            item.rect = gridStepped(item.rect, dirX, dirY, count, next.grid);
    m_doc.apply(next, tr("Move"), QStringLiteral("nudge"));
}

void EditorWindow::setGridStep(int step)
{
    // The step changes the guide only: no item moves.
    Profile next = m_doc.profile();
    next.grid.step = step;
    m_doc.apply(next, tr("Grid step"), QStringLiteral("gridStep"));
}

void EditorWindow::setGridOffset(int x, int y)
{
    Profile next = m_doc.profile();
    next.grid.offsetX = x;
    next.grid.offsetY = y;
    m_doc.apply(next, tr("Grid offset"), QStringLiteral("gridOffset"));
}

void EditorWindow::alignGridToSelection()
{
    // The grid lines go through the selected item's top-left corner. Only the grid changes.
    const int index = selectedIndex();
    if (index < 0)
        return;
    const Profile &p = m_doc.profile();
    const int step = std::max(1, p.grid.step);
    const QRectF rect = p.items.at(index).rect;
    auto mod = [step](double v) { return static_cast<int>(((std::lround(v) % step) + step) % step); };
    setGridOffset(mod(rect.left()), mod(rect.top()));
}

void EditorWindow::toggleShowGrid(bool on)
{
    m_showGrid = on;
    m_canvas->setGrid(m_doc.profile().grid, m_showGrid);
    saveLayoutSoon();
}

void EditorWindow::refreshGridBar()
{
    const Grid &grid = m_doc.profile().grid;
    {
        QSignalBlocker blocked(m_stepBox);
        m_stepBox->setCurrentText(QString::number(grid.step));
    }
    {
        QSignalBlocker x(m_gridOffsetX), y(m_gridOffsetY), show(m_showGridAction);
        m_gridOffsetX->setValue(grid.offsetX);
        m_gridOffsetY->setValue(grid.offsetY);
        m_showGridAction->setChecked(m_showGrid);
    }
    m_canvas->setGrid(grid, m_showGrid);
    m_inspector->setStep(grid.step);
}

void EditorWindow::pickSensor()
{
    if (m_feed.hub().catalogue().isEmpty())
        m_feed.hub().discover();
    const bool anySelected = !m_selectedIds.isEmpty();
    SensorPicker picker(&m_app, m_feed.hub().catalogue(), anySelected, this);
    // Opens on the sensor the selected items share (nothing when they differ).
    if (anySelected) {
        QString shared;
        bool same = true;
        for (const Item &item : m_doc.profile().items) {
            if (!m_selectedIds.contains(item.id))
                continue;
            if (shared.isNull())
                shared = item.binding.key;
            else if (item.binding.key != shared)
                same = false;
        }
        if (same && !shared.isEmpty())
            picker.selectKey(shared);
    }
    if (picker.exec() != QDialog::Accepted)
        return;
    if (picker.addAsNew()) {
        addItem(picker.kind(), picker.key());
        return;
    }
    const QString key = picker.key();
    // A button takes a Home Assistant entity, not a sensor binding; the other kinds take the sensor.
    const bool entity = key.startsWith(QLatin1String("ha/"));
    applyToSelected([key, entity](Item &i) {
        if (i.kind == ItemKind::Button && entity) {
            i.haEntity = key.mid(3);
            if (i.haService.isEmpty())
                i.haService = QStringLiteral("homeassistant.toggle");
            return;
        }
        i.binding.key = key;
    }, tr("Sensor"));
}

void EditorWindow::pickSensorForNewItem(ItemKind kind)
{
    if (m_feed.hub().catalogue().isEmpty())
        m_feed.hub().discover();
    SensorPicker picker(&m_app, m_feed.hub().catalogue(), false, this);
    if (picker.exec() != QDialog::Accepted || picker.key().isEmpty())
        return;
    addItem(kind, picker.key());
}
