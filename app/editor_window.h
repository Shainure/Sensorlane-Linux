// SPDX-License-Identifier: GPL-3.0-or-later
// The profile editor: the canvas with the live frame, a list of items (the layers), the
// inspector for the selected item, and a sensor picker. Everything is undoable.
#pragma once

#include "align.h"

#include "editor_document.h"
#include "editor_inspector.h"
#include "app_controller.h"
#include "feed.h"

#include <QPointer>

#include <QMainWindow>
#include <QTimer>

#include <functional>

class QTreeWidget;
class QTreeWidgetItem;
class QTabWidget;
class QComboBox;
class QToolButton;
class QSpinBox;
class QLineEdit;
class QPushButton;
// Where a drag was dropped in the layer list, relative to the row under the pointer.
enum class LayerDrop { Above, Below, On, Nowhere };

class EditorCanvas;
class QSplitter;
class Inspector;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

class EditorWindow : public QMainWindow
{
    Q_OBJECT

public:
    // The editor edits the panel's profile: `path` is opened when given, else the current one.
    EditorWindow(AppController &app, const QString &path, QWidget *parent = nullptr);
    ~EditorWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void moveEvent(QMoveEvent *event) override;

    // The window and panel sizes are saved shortly after each change, not only on close: a copy that is
    // stopped without closing (a restart) keeps them too.
    void saveLayoutSoon();
    void saveLayout();
    QTimer m_layoutSave;

private:
    void buildMenus();
    void newProfile();
    bool openFile(const QString &path);
    bool save();
    bool saveAs();
    bool maybeDiscard();

    void onChanged();
    void refreshLayers();
    void selectId(const QString &id);
    int selectedIndex() const;

    void addItem(ItemKind kind, const QString &key);
    void duplicateSelected();
    void deleteSelected();
    void moveSelected(int delta);
    void nudgeSelected(int dirX, int dirY, int count);   // arrows and the pad: every selected item, on the grid
    void pickSensor();
    void pickEntity();
    void pickSensorForNewItem(ItemKind kind);
    // Align and distribute: where the selected items go. The reference is the outer edges of the
    // selection, the key item (the one the selection started with), or the canvas.
    void alignSelected(AlignEdge edge);
    void distributeSelected(bool horizontal);
    void fitSelectedToValue();
    void matchSizeToKey(bool width, bool height);
    void setAlignReference(AlignReference reference);
    void updateAlignBar();
    QString keyId() const;  // the key item: the one the selection started with, else the first selected
    QList<QAction *> m_alignActions;        // two or more selected (one, against the canvas)
    QList<QAction *> m_distributeActions;   // three or more selected
    QList<QAction *> m_sizeActions;         // two or more selected: the key item's width, height or both
    QList<QAction *> m_referenceActions;    // selection, key item, canvas
    AlignReference m_alignReference = AlignReference::Selection;
    QString m_anchorId;  // the item the selection started with
    QAction *m_revertAction = nullptr;  // File > Revert to saved: enabled when there are unsaved changes and a file
    void revertToSaved();
    void applyToSelected(const std::function<void(Item &)> &change, const QString &label, const QString &mergeKey = QString());

    void updateTitle();

    void showFrame(const QImage &frame);  // the canvas's picture
    void renderDraft();                   // the unsaved profile, drawn with the current readings

    // The canvas panel: the profile's name, size, background color and picture.
    QWidget *buildCanvasPanel();
    void refreshCanvasPanel();
    void changeProfile(const std::function<void(Profile &)> &change, const QString &label, const QString &mergeKey = QString());
    void pickBackgroundImage();
    void pickBackgroundColor();

    AppController &m_app;
    Feed &m_feed;  // the app's one feed: the same readings as the panel
    Document m_doc;
    EditorCanvas *m_canvas;
    QTreeWidget *m_layers = nullptr;   // the items, grouped: a group row opens and closes
    QLineEdit *m_filter = nullptr;
    QPushButton *m_group = nullptr;
    QPushButton *m_ungroup = nullptr;
    QSet<QString> m_collapsed;          // the groups that are closed
    QStringList m_selectedIds;          // the selected items, front to back
    QStringList m_layerSignature;       // what the list was last built from
    void rebuildLayers();
    void dropLayer(const QString &key, bool isGroup, QTreeWidgetItem *target, LayerDrop where);
    void groupSelected();
    void fitAllTextWidths();
    void applyDefaultsToPanel();
    void applyDefaultPropertyToPanel(const QString &key, const QVariant &value);
    void setAllGroupsOpen(bool open);
    Inspector *m_inspector;
    QString m_selectedId;
    bool m_syncing = false;
    bool m_editing = false;
    bool m_loadingPanel = false;
    QSplitter *m_splitter = nullptr;
    QTabWidget *m_tabs = nullptr;      // Item, Canvas and Defaults
    // The grid bar above the canvas (see Grid): step, show grid, offset, and the arrow pad.
    QComboBox *m_stepBox = nullptr;
    QSpinBox *m_canvasMargin = nullptr;
    QAction *m_showGridAction = nullptr;
    QSpinBox *m_gridOffsetX = nullptr;
    QSpinBox *m_gridOffsetY = nullptr;
    bool m_showGrid = false;           // an editor setting, not part of the profile
    void setGridStep(int step);
    void setGridOffset(int x, int y);
    void alignGridToSelection();
    void toggleShowGrid(bool on);
    void refreshGridBar();
    class DefaultsPanel *m_defaults = nullptr;
    bool m_hadSelection = false;       // the tab follows the selection when it starts or stops
    bool m_closing = false;  // set while the window is being destroyed: its edits are no longer applied
    QLineEdit *m_profileName = nullptr;
    QSpinBox *m_canvasWidth = nullptr;
    QSpinBox *m_canvasHeight = nullptr;
    QPushButton *m_background = nullptr;
    QLineEdit *m_backgroundImage = nullptr;
    QComboBox *m_backgroundFit = nullptr;
    QSpinBox *m_backgroundOpacity = nullptr;
    QPushButton *m_backgroundOpacityReset = nullptr;
    QPushButton *m_backgroundReset = nullptr;
    QPushButton *m_marginReset = nullptr;
};
