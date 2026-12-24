#!/usr/bin/env bash
# Tests tools/serial_port.sh against a temp /dev: only /dev/cu.usbserial-16 is this project's board.
#   bash firmware/tools/tests/serial_port_test.sh
set -uo pipefail

tools_dir="$(cd "$(dirname "$0")/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export WORKOUT_DEV_DIR="$tmp"
unset ESPPORT
source "$tools_dir/serial_port.sh"

fail() { echo "FAIL: $1" >&2; exit 1; }

# only -16: printed, exit 0
touch "$tmp/cu.usbserial-16"
out="$(read_serial_port 2>&1)"; code=$?
[[ $code -eq 0 && "$out" == /dev/cu.usbserial-16 ]] || fail "only -16: exit $code, '$out'"

# -16 and -99999: still -16
touch "$tmp/cu.usbserial-99999"
out="$(read_serial_port 2>&1)"; code=$?
[[ $code -eq 0 && "$out" == /dev/cu.usbserial-16 ]] || fail "-16 and -99999: exit $code, '$out'"

# ESPPORT naming another board, with -16 present: refused
out="$(ESPPORT=/dev/cu.usbserial-99999 read_serial_port 2>&1)"; code=$?
[[ $code -eq 1 ]] || fail "ESPPORT=-99999: exit $code, '$out'"
# ESPPORT naming -16 itself is fine
out="$(ESPPORT=/dev/cu.usbserial-16 read_serial_port 2>&1)"; code=$?
[[ $code -eq 0 && "$out" == /dev/cu.usbserial-16 ]] || fail "ESPPORT=-16: exit $code, '$out'"

# only -99999: refused, the message names the port that is needed
rm "$tmp/cu.usbserial-16"
out="$(read_serial_port 2>&1)"; code=$?
[[ $code -eq 1 && "$out" == *"/dev/cu.usbserial-16"* ]] || fail "only -99999: exit $code, '$out'"

echo "serial_port_test ok"
