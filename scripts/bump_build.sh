#!/bin/sh
# Adds one to the build number kept beside the program, once per link. The editor's title shows it,
# so a stale binary is easy to spot. Usage: bump_build.sh <bin folder>
f="$1/build_number.txt"
n=$(cat "$f" 2>/dev/null || echo 0)
echo $((n + 1)) > "$f"
