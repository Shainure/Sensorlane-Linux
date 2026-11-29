#!/bin/sh
# Installs Sensorlane for the current user: builds the release, copies the program and a starter
# profile into your home folder, and adds the application menu entry and icon. Run it from anywhere:
#   ./install.sh
# Nothing here needs root. The optional RAPL power reading needs one root step, shown at the end.

set -e

ROOT="$(cd "$(dirname "$0")" && pwd)"
BIN_DIR="$HOME/.local/bin"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/sensorlane"
APPS_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICON_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
BUILD="$ROOT/build"

fail() {
    echo "error: $1" >&2
    exit 1
}

echo "Checking requirements..."
for command in qmake6 make g++; do
    command -v "$command" >/dev/null 2>&1 || fail "$command is not installed (on Arch/CachyOS: sudo pacman -S qt6-base base-devel)"
done
pkg-config --exists Qt6Widgets Qt6WebSockets Qt6DBus || fail "Qt 6 development files are missing (qt6-base, qt6-websockets)"

echo "Building (this takes a minute)..."
mkdir -p "$BUILD"
(cd "$BUILD" && qmake6 "$ROOT/sensorlane.pro" >/dev/null && make -j"$(nproc)" >/dev/null) \
    || fail "the build failed; run 'cd build && make' to see the errors"

echo "Installing the program to $BIN_DIR..."
mkdir -p "$BIN_DIR" "$DATA_DIR"
cp "$BUILD/bin/sensorlane" "$BIN_DIR/sensorlane"
[ -f "$BUILD/bin/build_number.txt" ] && cp "$BUILD/bin/build_number.txt" "$BIN_DIR/build_number.txt"

echo "Installing the starter profile to $DATA_DIR..."
cp "$ROOT/examples/starter.json" "$DATA_DIR/starter.json"

echo "Adding the application menu entry and icon..."
mkdir -p "$APPS_DIR" "$ICON_DIR"
cp "$ROOT/assets/sensorlane.svg" "$ICON_DIR/sensorlane.svg"
# The name matches the app's window class, so the taskbar and menus show this icon.
cat > "$APPS_DIR/sensorlane.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Sensorlane
GenericName=Sensor panel
Comment=Sensors on a panel, with Home Assistant
Exec=$BIN_DIR/sensorlane
Icon=sensorlane
Terminal=false
StartupNotify=false
Categories=Utility;System;
DESKTOP

if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
fi

echo
echo "Done. Start \"Sensorlane\" from the application menu, or run: $BIN_DIR/sensorlane"
echo "The app lives in the tray; Start with the system is in its menu."
echo
echo "Optional, for the CPU package power reading (needs root once):"
echo "  sudo $ROOT/scripts/root/install-root-sensors.sh"
