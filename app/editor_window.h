// SPDX-License-Identifier: GPL-3.0-or-later
// The profile editor: the canvas with the live frame, a list of items (the layers), the
// inspector for the selected item, and a sensor picker. Everything is undoable.
#pragma once

#include "editor_document.h"
#include "editor_inspector.h"
#include "app_controller.h"
#include "feed.h"

#include <QPointer>

#include <QMainWindow>
#include <QTimer>

#include <functional>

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
    QStringList idsExcept(int index) const;

    void addItem(ItemKind kind, const QString &key);
    void duplicateSelected();
    void deleteSelected();
    void moveSelected(int delta);
    void nudgeSelected(int dx, int dy);
    void pickSensor();
    void pickEntity();
    void pickSensorForNewItem(ItemKind kind);
    void applyToSelected(const std::function<void(Item &)> &change, const QString &label, const QString &mergeKey = QString());

    void updateTitle();

    void showFrame(const QImage &frame);  // the canvas's picture
    void renderDraft();                   // the unsaved profile, drawn with the current readings

    // The canvas panel: the profile's name, size, background colour and picture.
    QWidget *buildCanvasPanel();
    void refreshCanvasPanel();
    void changeProfile(const std::function<void(Profile &)> &change, const QString &label, const QString &mergeKey = QString());
    void pickBackgroundImage();
    void pickBackgroundColour();

    AppController &m_app;
    Feed &m_feed;  // the app's one feed: the same readings as the panel
    Document m_doc;
    EditorCanvas *m_canvas;
    QListWidget *m_layers;
    Inspector *m_inspector;
    QString m_selectedId;
    bool m_syncing = false;
    bool m_editing = false;
    bool m_loadingPanel = false;
    QSplitter *m_splitter = nullptr;
    bool m_closing = false;  // set while the window is being destroyed: its edits are no longer applied
    QLineEdit *m_profileName = nullptr;
    QSpinBox *m_canvasWidth = nullptr;
    QSpinBox *m_canvasHeight = nullptr;
    QPushButton *m_background = nullptr;
    QLineEdit *m_backgroundImage = nullptr;
    QComboBox *m_backgroundFit = nullptr;
};
