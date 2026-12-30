#!/bin/sh
# Host tests of the JK RS485 components (no ESP32 and no BMS needed).
# Usage: tests/rs485_host/run.sh [path to components/]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
comp=${1:-$here/../../components}
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
factor() { sed -nE "s/^ *$1: *\[[^,]+,[^,]+,[^,]+, *([0-9]+),.*/\1/p" "$comp/jk_rs485_bms/number/__init__.py"; }
cxx="g++ -std=gnu++20 -g -O1 -fsanitize=address,undefined -w -I$here/stubs -I$comp"
(
  $cxx "$here/test_rx_buffer.cpp" "$comp"/jk_rs485_sniffer/*.cpp -o "$out/rx"
  "$out/rx" > "$out/rx.txt" 2>&1
) & rx=$!
(
  $cxx "$here/test_polling.cpp" "$comp"/jk_rs485_sniffer/*.cpp -o "$out/p"
  "$out/p" > "$out/p.txt" 2>&1
) & polling=$!
(
  $cxx "$here/test_live.cpp" "$comp"/jk_rs485_sniffer/*.cpp "$comp"/jk_rs485_bms/*.cpp \
    "$comp"/jk_rs485_bms/number/*.cpp "$comp"/jk_rs485_bms/switch/*.cpp -o "$out/l"
  "$out/l" > "$out/l.txt" 2>&1
) & live=$!
(
  $cxx "$here/test_watch.cpp" "$comp"/jk_rs485_sniffer/*.cpp "$comp"/jk_rs485_bms/*.cpp \
    "$comp"/jk_rs485_bms/number/*.cpp "$comp"/jk_rs485_bms/switch/*.cpp -o "$out/w"
  "$out/w" > "$out/w.txt" 2>&1
) & watch=$!
status=0
if cmp "$comp/jk_rs485_bms/jk_alarms.h" "$comp/jk_bms_ble/jk_alarms.h"; then
  echo "PASS  same table of alarms by cable and by Bluetooth"
else
  echo "FAIL  jk_alarms.h is not the same in both components"; status=1
fi
$cxx "$here/test_rs485.cpp" "$comp"/jk_rs485_sniffer/*.cpp "$comp"/jk_rs485_bms/*.cpp \
  "$comp"/jk_rs485_bms/number/*.cpp "$comp"/jk_rs485_bms/switch/*.cpp -o "$out/t"
"$out/t" "$(factor CONF_SHORT_CIRCUIT_PROTECTION_DELAY)" "$(factor CONF_PRECHARGING_TIME_FROM_DISCHARGE)" || status=1
wait $rx || status=1
wait $polling || status=1
wait $live || status=1
wait $watch || status=1
cat "$out/rx.txt" "$out/p.txt" "$out/l.txt" "$out/w.txt"
exit $status
