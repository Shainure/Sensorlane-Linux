#!/bin/sh
# Removes what install.sh put in your home folder. Your settings and profiles in ~/.config/sensorlane stay.
set -e

BIN_DIR="$HOME/.local/bin"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/sensorlane"
APPS_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICON="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps/sensorlane.svg"

pkill -x sensorlane 2>/dev/null || true
rm -f "$BIN_DIR/sensorlane" "$BIN_DIR/build_number.txt" "$APPS_DIR/sensorlane.desktop" "$ICON"
rm -rf "$DATA_DIR"
rm -f "${HOME}/.config/autostart/sensorlane.desktop"
if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
fi
echo "Removed. Your settings are still in ~/.config/sensorlane (delete that folder too if you want them gone)."
