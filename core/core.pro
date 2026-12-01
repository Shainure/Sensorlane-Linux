TEMPLATE = lib
CONFIG += staticlib c++17
QT += core core-private gui network websockets dbus
TARGET = sensorlane-core
DESTDIR = $$OUT_PWD/../lib
INCLUDEPATH += $$PWD
HEADERS += \
    sysfs.h \
    sensor.h \
    sensorhub.h \
    sources.h \
    profile.h \
    profile_edit.h \
    homeassistant.h \
    secret_store.h \
    names.h \
    layers.h \
    bundle.h \
    defaults.h \
    renderer.h \
    align.h
SOURCES += \
    sysfs.cpp \
    sensorhub.cpp \
    source_hwmon.cpp \
    source_system.cpp \
    source_storage.cpp \
    source_net.cpp \
    source_gpu.cpp \
    source_clock.cpp \
    source_power.cpp \
    source_smart.cpp \
    profile.cpp \
    profile_edit.cpp \
    homeassistant.cpp \
    secret_store.cpp \
    names.cpp \
    layers.cpp \
    bundle.cpp \
    defaults.cpp \
    renderer.cpp \
    align.cpp
