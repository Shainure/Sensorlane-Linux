// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_window.h"

#include "editor_canvas.h"
#include "profile_edit.h"
#include "desktop_window.h"
#include "desktop_state.h"
#include "editor_inspector.h"
#include "sensor_picker.h"

#include <QAction>
#include <QPointF>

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
#include <QInputDialog>
#include <QLineEdit>
#include <QTreeWidget>
#include <QIcon>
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

QString kindLabel(const Item &item)
{
    return QStringLiteral("%1  (%2)").arg(item.id, itemKindToString(item.kind));
}

}  // namespace

EditorWindow::EditorWindow(AppController &app, const QString &path, QWidget *parent)
    : QMainWindow(parent), m_app(app), m_feed(app.feed()), m_doc(app.feed().profile())
{
    setWindowTitle(QStringLiteral("Sensorlane editor"));
    // The icon shows in the taskbar (no desktop entry is installed yet, so the window's own icon is used).
    setWindowIcon(QIcon::fromTheme(QStringLiteral("document-edit"), QIcon::fromTheme(QStringLiteral("accessories-text-editor"))));

    // The left panel: the items (the front at the top), grouped, with a filter and its buttons.
    m_layers = new QTreeWidget;
    m_layers->setHeaderHidden(true);
    m_layers->setRootIsDecorated(true);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Filter items"));
    auto *openAll = new QPushButton(tr("Expand all"));
    auto *closeAll = new QPushButton(tr("Collapse all"));
    m_group = new QPushButton(tr("Group…"));
    m_group->setToolTip(tr("Put the selected item in a group, or move it to another group"));
    m_ungroup = new QPushButton(tr("Ungroup"));
    m_ungroup->setToolTip(tr("Take the selected item out of its group"));
    connect(m_filter, &QLineEdit::textChanged, this, [this] { m_layerSignature.clear(); refreshLayers(); });
    connect(openAll, &QPushButton::clicked, this, [this] { setAllGroupsOpen(true); });
    connect(closeAll, &QPushButton::clicked, this, [this] { setAllGroupsOpen(false); });
    connect(m_group, &QPushButton::clicked, this, [this] { groupSelected(); });
    connect(m_ungroup, &QPushButton::clicked, this, [this] {
        const int index = selectedIndex();
        if (index < 0)
            return;
        Profile next = m_doc.profile();
        next.items[index].group.clear();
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
    // The right panel scrolls: its contents change with the item's kind, and must not resize the window.
    auto *inspectorContent = new QWidget;
    auto *inspectorLayout = new QVBoxLayout(inspectorContent);
    inspectorLayout->addWidget(buildCanvasPanel());
    inspectorLayout->addWidget(m_inspector);
    inspectorLayout->addStretch(1);
    auto *inspectorScroll = new QScrollArea;
    inspectorScroll->setWidget(inspectorContent);
    inspectorScroll->setWidgetResizable(true);
    inspectorScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    inspectorScroll->setMinimumWidth(300);

    m_splitter = new QSplitter;
    m_splitter->addWidget(left);
    m_splitter->addWidget(m_canvas);
    m_splitter->addWidget(inspectorScroll);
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
        if (settings.contains(QStringLiteral("geometry")))
            restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
        else
            resize(1280, 780);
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
    connect(m_layers, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *current) {
        if (m_syncing || !current || current->data(0, Qt::UserRole).isNull())
            return;  // a group row is not an item: it only opens and closes
        m_selectedId = current->data(0, Qt::UserRole).toString();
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
        onChanged();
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
        m_doc.endEdit(label);
    });
    connect(m_canvas, &EditorCanvas::nudged, this, [this](int dx, int dy) { nudgeSelected(dx, dy); });

    connect(m_inspector, &Inspector::edit, this, [this](Inspector::Change change, const QString &label, const QString &mergeKey) {
        applyToSelected(change, label, mergeKey);
    });
    connect(m_inspector, &Inspector::pickSensorRequested, this, [this] { pickSensor(); });
    connect(m_inspector, &Inspector::pickEntityRequested, this, [this] { pickEntity(); });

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
        const QString path = QFileDialog::getOpenFileName(this, tr("Open profile"), QString(), tr("Profiles (*.json)"));
        if (!path.isEmpty())
            openFile(path);
    });
    file->addAction(tr("&Save"), QKeySequence::Save, this, [this] { save(); });
    file->addAction(tr("Save &As…"), QKeySequence::SaveAs, this, [this] { saveAs(); });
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

    auto *insert = menuBar()->addMenu(tr("&Insert"));
    insert->addAction(tr("Text"), this, [this] { addItem(ItemKind::Text, QString()); });
    insert->addAction(tr("Rectangle"), this, [this] { addItem(ItemKind::Rect, QString()); });
    insert->addAction(tr("Sensor item…"), QKeySequence(QStringLiteral("Ctrl+I")), this, [this] { pickSensor(); });
    insert->addAction(tr("Button (Home Assistant)"), this, [this] { addItem(ItemKind::Button, QString()); });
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
    QString path = QFileDialog::getSaveFileName(this, tr("Save profile"), m_doc.path().isEmpty() ? QStringLiteral("profile.json") : m_doc.path(),
                                                tr("Profiles (*.json)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QLatin1String(".json")))
        path += QLatin1String(".json");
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
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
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

QStringList EditorWindow::idsExcept(int index) const
{
    QStringList ids;
    const Profile &p = m_doc.profile();
    for (int i = 0; i < p.items.size(); ++i) {
        if (i != index)
            ids << p.items.at(i).id;
    }
    return ids;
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

    layout->addWidget(editorField(tr("Name"), m_profileName, box));
    layout->addWidget(editorRow({editorField(tr("Width"), m_canvasWidth, box), editorField(tr("Height"), m_canvasHeight, box)}, box));
    layout->addWidget(editorField(tr("Background"), m_background, box));
    layout->addWidget(editorField(tr("Picture"), pictureRow, box));
    layout->addWidget(editorField(tr("Fit"), m_backgroundFit, box));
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
    connect(m_background, &QPushButton::clicked, this, [this] { pickBackgroundColour(); });
    connect(browse, &QPushButton::clicked, this, [this] { pickBackgroundImage(); });
    connect(clear, &QPushButton::clicked, this, [this] {
        changeProfile([](Profile &p) { p.backgroundImage.clear(); }, tr("Remove picture"));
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
    m_background->setText(p.background.name(QColor::HexRgb));
    m_background->setStyleSheet(QStringLiteral("text-align: left; padding-left: 8px; background: %1;").arg(p.background.name(QColor::HexRgb)));
    if (m_backgroundImage->text() != p.backgroundImage)
        m_backgroundImage->setText(p.backgroundImage);
    m_backgroundFit->setCurrentIndex(std::max(0, m_backgroundFit->findData(p.backgroundFit)));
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

void EditorWindow::pickBackgroundColour()
{
    const QColor c = QColorDialog::getColor(m_doc.profile().background, this, tr("Background"));
    if (!c.isValid())
        return;
    changeProfile([c](Profile &p) { p.background = c; }, tr("Background colour"));
}

void EditorWindow::onChanged()
{
    refreshCanvasPanel();
    m_canvas->setProfile(m_doc.profile());
    renderDraft();
    // The selection follows the id, so it survives undo, redo and reordering.
    const int index = selectedIndex();
    if (index < 0)
        m_selectedId.clear();
    m_canvas->setSelected(index);
    refreshLayers();
    // The sensor's own unit is what the Unit field shows when no override is set.
    QString defaultUnit;
    if (index >= 0 && m_doc.profile().items.at(index).binding.isSet())
        defaultUnit = m_feed.hub().info(m_doc.profile().items.at(index).binding.key).unit;
    m_inspector->setItem(index >= 0 ? &m_doc.profile().items.at(index) : nullptr, idsExcept(index), defaultUnit);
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
    const int index = selectedIndex();
    m_syncing = true;
    QTreeWidgetItem *target = nullptr;
    if (index >= 0) {
        const QString id = p.items.at(index).id;
        QTreeWidgetItemIterator it(m_layers);
        while (*it && !target) {
            if ((*it)->data(0, Qt::UserRole).toString() == id && !(*it)->data(0, Qt::UserRole).isNull())
                target = *it;
            ++it;
        }
    }
    if (target) {
        if (m_layers->currentItem() != target)
            m_layers->setCurrentItem(target);
    } else {
        m_layers->setCurrentItem(nullptr);
    }
    m_syncing = false;
    m_group->setEnabled(index >= 0);
    m_ungroup->setEnabled(index >= 0 && !p.items.at(index).group.isEmpty());
}

void EditorWindow::rebuildLayers()
{
    const Profile &p = m_doc.profile();
    const QString filter = m_filter->text().trimmed();
    m_syncing = true;
    m_layers->clear();
    QHash<QString, QTreeWidgetItem *> groupRows;
    for (int i = p.items.size() - 1; i >= 0; --i) {
        const Item &item = p.items.at(i);
        const QString label = kindLabel(item);
        if (!filter.isEmpty() && !label.contains(filter, Qt::CaseInsensitive)
            && !item.group.contains(filter, Qt::CaseInsensitive) && !item.name.contains(filter, Qt::CaseInsensitive))
            continue;
        auto *row = new QTreeWidgetItem(QStringList{label});
        row->setData(0, Qt::UserRole, item.id);
        if (item.group.isEmpty()) {
            m_layers->addTopLevelItem(row);
            continue;
        }
        QTreeWidgetItem *&groupRow = groupRows[item.group];
        if (!groupRow) {
            // A group takes the place of its front-most item in the list.
            groupRow = new QTreeWidgetItem(QStringList{item.group});
            groupRow->setData(0, Qt::UserRole + 1, item.group);
            groupRow->setFlags(Qt::ItemIsEnabled);
            QFont bold = groupRow->font(0);
            bold.setBold(true);
            groupRow->setFont(0, bold);
            m_layers->addTopLevelItem(groupRow);
        }
        groupRow->addChild(row);
    }
    // Groups are open unless closed, and open while a filter shows their items.
    for (auto it = groupRows.constBegin(); it != groupRows.constEnd(); ++it) {
        QTreeWidgetItem *row = it.value();
        const bool open = !m_collapsed.contains(it.key()) || !filter.isEmpty();
        row->setExpanded(open);
        row->setText(0, QStringLiteral("%1  (%2)").arg(it.key()).arg(row->childCount()));
    }
    m_syncing = false;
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
    const int index = selectedIndex();
    if (index < 0)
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
                                               existing, existing.indexOf(p.items.at(index).group), true, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    m_collapsed.remove(name);  // the group opens to show the item
    Profile next = p;
    next.items[index].group = name;
    m_doc.apply(next, tr("Group"));
}

void EditorWindow::selectId(const QString &id)
{
    m_selectedId = id;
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
}

void EditorWindow::applyToSelected(const std::function<void(Item &)> &change, const QString &label, const QString &mergeKey)
{
    if (m_closing)
        return;
    const int index = selectedIndex();
    if (index < 0)
        return;
    Profile next = m_doc.profile();
    const QString oldId = next.items[index].id;
    change(next.items[index]);
    // A rename keeps the item selected: the selection follows the id.
    if (next.items[index].id != oldId && m_selectedId == oldId)
        m_selectedId = next.items[index].id;
    m_doc.apply(next, label, mergeKey);
}

void EditorWindow::addItem(ItemKind kind, const QString &key)
{
    Profile next = m_doc.profile();
    const QPointF centre(next.width / 4.0, next.height / 4.0);
    Item item = newItem(kind, key, centre);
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
    const int index = selectedIndex();
    if (index < 0)
        return;
    Profile next = m_doc.profile();
    next.items.removeAt(index);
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

void EditorWindow::nudgeSelected(int dx, int dy)
{
    applyToSelected([dx, dy](Item &i) { i.rect.translate(dx, dy); }, tr("Nudge"), QStringLiteral("nudge"));
}

void EditorWindow::pickSensor()
{
    if (m_feed.hub().catalogue().isEmpty())
        m_feed.hub().discover();
    SensorPicker picker(&m_app, m_feed.hub().catalogue(), selectedIndex() >= 0, this);
    if (picker.exec() != QDialog::Accepted)
        return;
    if (picker.addAsNew()) {
        addItem(picker.kind(), picker.key());
        return;
    }
    const QString key = picker.key();
    const int index = selectedIndex();
    const bool isButton = index >= 0 && m_doc.profile().items.at(index).kind == ItemKind::Button;
    if (isButton && key.startsWith(QLatin1String("ha/"))) {
        // A button takes a Home Assistant entity, not a sensor binding.
        const QString entity = key.mid(3);
        applyToSelected([entity](Item &i) {
            i.haEntity = entity;
            if (i.haService.isEmpty())
                i.haService = QStringLiteral("homeassistant.toggle");
        }, tr("Entity"));
        return;
    }
    applyToSelected([key](Item &i) { i.binding.key = key; }, tr("Sensor"));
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
