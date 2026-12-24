#!/usr/bin/env python3
"""Read the device's serial log (DTR/RTS held low) for N seconds (copied from esp32-music-display, without its unlock).

Usage (with the ESP-IDF Python, which has pyserial; tools/device.sh monitor runs it):
  python -I tools/serial_log.py /dev/cu.usbserial-16 30 [reset]

`reset` pulses EN once so you see a fresh boot. Keep captures short (<= 40 s) and never run one while a queued flash
(tools/queue-device.sh) is pending: the serial port is shared and a capture breaks the flash.
Holds the port's lock (tools/device_lock.py), unless DEVICE_LOCK_HELD is set (tools/device.sh already holds it).
"""
import contextlib
import importlib.util
import os
import sys
import time


def read_tool(name):
    """A module from this folder, loaded by path: -I leaves this folder off sys.path."""
    spec = importlib.util.spec_from_file_location(name, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                                     f"{name}.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


device_lock = read_tool("device_lock")


def log_line(text):
    sys.stdout.write(text)
    sys.stdout.flush()


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    port_name, seconds = args[0], float(args[1])
    device_lock.require_project_port(port_name)  # before pyserial is even imported: a wrong port never opens
    import serial  # only the IDF Python has it
    is_reset = len(args) > 2 and args[2] == "reset"
    held = contextlib.nullcontext() if os.environ.get("DEVICE_LOCK_HELD") else device_lock.hold(port_name,
                                                                                                "serial_log.py")
    with held:
        if is_reset:  # pulse EN (RTS) once, boot normally (DTR high = GPIO0 high)
            pulse = serial.Serial(); pulse.port = port_name; pulse.dtr = False; pulse.rts = False; pulse.open()
            pulse.rts = True; time.sleep(0.2); pulse.rts = False; pulse.close()
        end = time.time() + seconds
        while time.time() < end:
            try:
                link = serial.Serial(); link.port = port_name; link.baudrate = 115200; link.timeout = 0.5
                link.dtr = False; link.rts = False  # set before open: no auto-reset (macOS restarts it anyway)
                link.open()
                with link:
                    while time.time() < end:
                        line = link.readline()
                        if line:
                            log_line(line.decode("utf-8", "replace"))
            except Exception as error:
                log_line(f"-- serial lost ({error}); retrying\n")
                time.sleep(1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
