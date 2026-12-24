#!/usr/bin/env python3
"""One user of the board's serial port at a time: flash, monitor, coredump, erase, backup, restore and log reads.

  tools/device_lock.py <port> <label> -- <command...>   runs the command while holding the port's lock

The lock is an flock on <LOCK_DIR>/device-<port name>.lock ($DEVICE_LOCK_DIR, else a folder in the system's temp
folder). The kernel drops it when the holder exits, crashes or is killed, so a stale
lock can't block the port. A second user waits (printing who holds it) up to DEVICE_LOCK_TIMEOUT_S (default 900 s),
then fails. tools/device.sh takes it for every port action; tools/serial_log.py takes it for its read.
"""
import contextlib
import fcntl
import os
import subprocess
import sys
import tempfile
import time

# This project's board and no other (CLAUDE.md, "Device"; the same rule as tools/serial_port.sh).
PROJECT_PORT = "/dev/cu.usbserial-16"
LOCK_DIR = os.environ.get("DEVICE_LOCK_DIR", os.path.join(tempfile.gettempdir(), "device-locks"))
POLL_S = 2.0


def require_project_port(port):
    """Exits with a message unless port is this project's board."""
    if port != PROJECT_PORT:
        print(f"serial port: {port} is not this project's board; only {PROJECT_PORT} may be used", file=sys.stderr)
        sys.exit(1)


def get_lock_path(port):
    return os.path.join(LOCK_DIR, f"device-{os.path.basename(port)}.lock")


@contextlib.contextmanager
def hold(port, label, timeout_s=None):
    """Holds the port's lock for the with block; waits while someone else holds it."""
    if timeout_s is None:
        timeout_s = float(os.environ.get("DEVICE_LOCK_TIMEOUT_S", "900"))
    os.makedirs(LOCK_DIR, mode=0o700, exist_ok=True)
    lock_file = open(os.open(get_lock_path(port), os.O_RDWR | os.O_CREAT, 0o600), "a+")
    deadline = time.monotonic() + timeout_s
    told = False
    while True:
        try:
            fcntl.flock(lock_file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            break
        except BlockingIOError:
            if not told:
                lock_file.seek(0)
                holder = lock_file.read().strip() or "another process"
                print(f"device_lock: {port} is in use by {holder}; waiting", file=sys.stderr, flush=True)
                told = True
            if time.monotonic() >= deadline:
                raise TimeoutError(f"device_lock: {port} still in use after {timeout_s:.0f} s")
            time.sleep(POLL_S)
    lock_file.seek(0)
    lock_file.truncate()
    lock_file.write(f"{label} (pid {os.getpid()}, since {time.strftime('%H:%M:%S')})\n")
    lock_file.flush()
    try:
        yield
    finally:
        lock_file.seek(0)
        lock_file.truncate()
        lock_file.flush()
        fcntl.flock(lock_file, fcntl.LOCK_UN)
        lock_file.close()


def main():
    if len(sys.argv) < 5 or sys.argv[3] != "--":
        print("usage: tools/device_lock.py <port> <label> -- <command...>", file=sys.stderr)
        return 2
    port, label, command = sys.argv[1], sys.argv[2], sys.argv[4:]
    try:
        with hold(port, label):
            return subprocess.call(command)
    except TimeoutError as error:
        print(error, file=sys.stderr)
        return 75


if __name__ == "__main__":
    sys.exit(main())
