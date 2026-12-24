# Sourced by the device scripts: the board's serial port. This project's board is /dev/cu.usbserial-16 and no other
# (CLAUDE.md, "Device": owner, 2026-12-24); /dev/cu.usbserial-110 and /dev/cu.usbmodem1323201 belong to other
# projects. Every port action goes through here: it prints /dev/cu.usbserial-16, or exits 1 with a message.
# ESPPORT may only name that same port. WORKOUT_DEV_DIR replaces /dev (the tool tests use a temp folder).
#   source tools/serial_port.sh; port="$(read_serial_port)" || exit 1
read_serial_port() {
  local port_name=cu.usbserial-16
  local port_path=/dev/$port_name
  if [[ -n "${ESPPORT:-}" && "$ESPPORT" != "$port_path" ]]; then
    echo "serial port: ESPPORT=$ESPPORT is not this project's board; only $port_path may be used" >&2
    return 1
  fi
  if [[ ! -e "${WORKOUT_DEV_DIR:-/dev}/$port_name" ]]; then
    echo "serial port: $port_path is not there; plug the board in (macOS may renumber a port after a replug: ask the owner)" >&2
    return 1
  fi
  echo "$port_path"
}
