TEMPLATE = app
TARGET = sensorlane
QT += core gui widgets network websockets dbus
CONFIG += c++17
DESTDIR = $$OUT_PWD/../bin
INCLUDEPATH += $$PWD/../core
LIBS += -L$$OUT_PWD/../lib -lsensorlane-core

SOURCES += version.cpp main.cpp app_controller.cpp ha_settings_dialog.cpp defaults_panel.cpp tray_item.cpp dbusmenu.cpp kwin_panel.cpp settings.cpp desktop_window.cpp desktop_state.cpp editor_document.cpp editor_canvas.cpp editor_inspector.cpp editor_window.cpp sensor_picker.cpp align_icons.cpp flow_layout.cpp
HEADERS += app_controller.h ha_settings_dialog.h defaults_panel.h tray_item.h dbusmenu.h kwin_panel.h settings.h version.h feed.h desktop_window.h desktop_state.h editor_document.h editor_canvas.h editor_inspector.h editor_window.h sensor_picker.h align_icons.h flow_layout.h

# After each link, the build number beside the program goes up by one.
QMAKE_POST_LINK = sh $$PWD/../scripts/bump_build.sh $$DESTDIR
PRE_TARGETDEPS += $$OUT_PWD/../lib/libsensorlane-core.a
