#!/usr/bin/env bash
# Fetches 26 old OpenTTD installers from the project's own server, for test-remove.sh.
mkdir -p /opt/px/old/inst && cd /opt/px/old/inst
get() { [ -s "$2" ] || curl -sfL --max-time 90 -o "$2" "$1" || { echo "no: $1"; rm -f "$2"; }; }
B=https://cdn.openttd.org/openttd-releases
for v in 0.4.8 0.5.3 0.6.3 0.7.5 1.0.5 1.1.5 1.4.4 1.10.3; do for a in win32 win64; do get $B/$v/openttd-$v-windows-$a.exe openttd-$v-$a.exe & done; wait; done
for v in 1.11.2 12.2 13.4 14.1 15.0 16.0; do for a in win32 win64; do get $B/$v/openttd-$v-windows-$a.exe openttd-$v-$a.exe & done; wait; done
ls -la | awk '{print $5,$9}'; df -h / | tail -1
