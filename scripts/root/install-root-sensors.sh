#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Root-only setup for Sensorlane, run once (and again after a kernel update if needed):
#
#   sudo sh scripts/root/install-root-sensors.sh                    CPU package power (RAPL)
#   sudo sh scripts/root/install-root-sensors.sh --board nct6775    also the motherboard's sensors
#
# RAPL: the energy counter is root-only by default; a udev rule makes it readable (read-only data).
# Board: the Super I/O driver for the motherboard's fans and voltages. It is loaded now and at every
#   boot (/etc/modules-load.d/sensorlane-board.conf). Find the right name with `sensors-detect`, or
#   try nct6775 (Nuvoton) and check `sensorlane --list-sensors` for fan readings.
# NVMe life needs no root: it is read through UDisks.
set -eu

usage() {
    echo "usage: sudo sh $0 [--board <kernel module name>]" >&2
    exit 2
}

BOARD=""
while [ $# -gt 0 ]; do
    case "$1" in
        --board) [ $# -ge 2 ] || usage; BOARD="$2"; shift 2 ;;
        -h|--help) usage ;;
        *) usage ;;
    esac
done

if [ "$(id -u)" -ne 0 ]; then
    echo "run this as root: sudo sh $0 ${BOARD:+--board $BOARD}" >&2
    exit 1
fi

# 1. RAPL energy counter: readable by everyone.
cat > /etc/udev/rules.d/90-sensorlane-rapl.rules <<'RULES'
SUBSYSTEM=="powercap", KERNEL=="intel-rapl:0", ACTION=="add|change", RUN+="/bin/chmod 0444 /sys$devpath/energy_uj"
RULES
for f in /sys/class/powercap/intel-rapl:*/energy_uj; do
    [ -e "$f" ] && chmod 0444 "$f"
done
udevadm control --reload-rules
udevadm trigger --subsystem-match=powercap || true
echo "CPU power: $(cat /sys/class/powercap/intel-rapl:0/energy_uj >/dev/null 2>&1 && echo readable || echo NOT readable)"

# 2. Motherboard sensors: a kernel module, loaded now and at boot.
if [ -n "$BOARD" ]; then
    case "$BOARD" in
        *[!a-z0-9_]*|"") echo "the module name must be lower case letters, digits and underscores" >&2; exit 2 ;;
    esac
    modinfo "$BOARD" >/dev/null 2>&1 || { echo "no kernel module called $BOARD on this system" >&2; exit 1; }
    # Load first: a module that fails to load is not written to the boot file, so it cannot fail every boot.
    modprobe "$BOARD"
    mkdir -p /etc/modules-load.d
    echo "$BOARD" > /etc/modules-load.d/sensorlane-board.conf   # overwritten, not appended: running again is safe
    fans=0
    for f in /sys/class/hwmon/hwmon*/fan*_input; do
        [ -e "$f" ] && fans=$((fans + 1))
    done
    echo "board: $BOARD loaded at boot; $fans fan readings found (run sensorlane --list-sensors to see them)"
fi

echo "done."
