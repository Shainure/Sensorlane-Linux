#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Gives Sensorlane one root-only reading, once: CPU package power. RAPL's energy counter is root-only
# by default; a udev rule makes it readable. (NVMe life needs no root: it is read through UDisks.)
# Run as root:  sudo sh scripts/root/install-root-sensors.sh
set -eu
if [ "$(id -u)" -ne 0 ]; then
    echo "run this as root: sudo sh $0" >&2
    exit 1
fi
here=$(cd "$(dirname "$0")" && pwd)

# 1. RAPL energy counter: readable by everyone (it is read-only data).
cat > /etc/udev/rules.d/90-sensorlane-rapl.rules <<'RULES'
SUBSYSTEM=="powercap", KERNEL=="intel-rapl:0", ACTION=="add|change", RUN+="/bin/chmod 0444 /sys$devpath/energy_uj"
RULES
for f in /sys/class/powercap/intel-rapl:*/energy_uj; do
    [ -e "$f" ] && chmod 0444 "$f"
done
udevadm control --reload-rules
udevadm trigger --subsystem-match=powercap || true

echo "done. CPU power: $(cat /sys/class/powercap/intel-rapl:0/energy_uj 2>/dev/null >/dev/null && echo readable || echo NOT readable)"
