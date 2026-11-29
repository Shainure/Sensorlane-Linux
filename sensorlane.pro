# Sensorlane: top level. Build with: qmake6 sensorlane.pro && make -j$(nproc)
TEMPLATE = subdirs
SUBDIRS = core app tests
app.depends = core
tests.depends = core
