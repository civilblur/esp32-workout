#!/usr/bin/env python3
"""One serial session on the board: waits for the app to start, sends each step and waits for its answer, and prints
a short summary (design "Device checks without the user"). tools/device.sh run <steps…> runs it with the IDF Python
(pyserial) and the port's lock held; on its own it takes the lock itself (tools/device_lock.py).

  python -I tools/device_run.py --port /dev/cu.usbserial-16 "tap-text Svenska" "tap-text Fortsätt" "watch 10"

Opening the port restarts the board (macOS, the USB bridge), so every run starts with a fresh boot and waits for
`app started` and, after a normal start, for the boot screen to hand over (`boot: home` or `boot: wifi setup`), so the
first tap lands on HOME or the Wi-Fi list. Steps
(each one argument):
  watch <s>           read the log for s seconds, printing the lines that matter
  wifi-wait <s>       wait up to s seconds for `network: connected` (the board's saved network); else `skipped: no
                      Wi-Fi on the board`, and the run carries on
  watch-net <s>, refresh, qr-url, http-get <path>, http-post <path> @<file>
                      need Wi-Fi: without a link they print `skipped: no Wi-Fi on the board` and the run carries on
  qr-url              (test builds) the phone setup page's address with its setup token; the run keeps both for:
  http-get <path>     a request from this Mac to the board's page server (the address qr-url printed), with the token:
                      its status, type and size (never its body); then the same without the token, which must be 403
  http-post <path> @<file>
                      the file (relative to the repo) as a JSON body, with the token: its status (200 expected)
                      A request that gets no answer is reported first as maybe blocked by the Mac's firewall
                      (docs/OWNER-NOTES.md), then as the board not reachable from the Mac.
  wifi-join           optional, no step needs it: joins the network named in the main checkout's .env (WIFI_SSID,
                      WIFI_PASSWORD; the file must be mode 600). The values go to the board hex-encoded over the
                      serial line only: never printed, logged, or put in argv
  crash               (test builds) a deliberate panic; waits for the next start
  anything else       a serial command (app/model/serial_command.h) sent as is: tap X Y, drag X0 Y0 X1 Y1 MS,
                      tap-text TEXT, type TEXT (keys of the keyboard or, on the pairing page, the number pad
                      shown), memory, log-dump, erase-user-data;
                      waits for its answer `serial: <word>: …`
What the run prints never names a Wi-Fi network, shows typed text or the setup token (run.log keeps the first two, never
the token: it shows as <token> in both): a network
name from any line (the app's `wifi:` lines, the adapter's `network: joining "…"`, ESP-IDF's `wifi:connected with …`,
also when a crash tail or log-dump replays them) shows as <ssid> on every later line; `type` shows only how many
characters it typed; `tap-text` shows its text only when it is a screen word (one of the copy table's,
components/copy/include/copy/copy_table.inc), else <text> (a network's name is never a screen word).
A step whose answer says it failed (a text not shown, a key not found) stops the run (exit 1). This script never
erases NVS by itself: only an `erase-user-data` step, in a test build, does.
The whole log: <main checkout>/firmware/build/device-out/run.log, or the file --log names (tools/board-day.sh: a unique one).
"""
import argparse
import contextlib
import importlib.util
import os
import re
import stat
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
START_WAIT_S = 40
ANSWER_WAIT_S = 15
RESTART_WAIT_S = 60
SKIP_LINE = "skipped: no Wi-Fi on the board"
START_LINE = "app started;"  # not "memory app started:", which comes right after it
# The boot screen (app/model/boot_sequence.h) shows from `app started` until it hands over to HOME or the Wi-Fi list:
# a tap before that lands on it ("label not shown"). Its longest run: SEARCHING 10 s, JOINING 15 s, CLOCK 10 s, the
# count-up, fade and verdict about 2.3 s; then the next screen loads from the main loop. A safe start keeps it (START
# AGAIN is a step's to tap).
BOOT_ENDS = ("app: boot: home", "app: boot: wifi setup")
SAFE_START = "app: safe start"
BOOT_WAIT_S = 45
BOOT_SETTLE_S = 0.5  # the next screen is loaded by a posted job after the boot line
NET_STEPS = ("watch-net", "refresh", "qr-url", "http-get", "http-post")
FAILED_ANSWERS = ("not shown", "no key", "not saved", "no app running", "not a network", "not erased", "the clock is not",
                  "not in this build", "no such day", "already running")
SHOWN_KEYS = ("serial:", "app: wifi:", "network:", "saved Wi-Fi", "app started", "safe start", "reset reason",
              "setup step", "app: boot:", "crash", "Guru", "abort()", "slow job", " E (", "app: memory", "health",
              "before the display started", "log-dump:", "app: clock:",
              "http:", "sntp:")
DUMP_END = "log-dump: end"  # logbook::print_log_dump's last line
# The network adapter's link lines (`network: connected, address …`), and the older `wifi:` ones.
LINK_UP = ("network: connected", "wifi: connected")
WIFI_LINE = re.compile(r"\b(?:wifi: (connected|joining|no saved|wrong password|unreachable|off)"
                       r"|network: (connected|joining|disconnected|left the network|Wi-Fi off))")
# Where a line names a Wi-Fi network: the adapter's quoted join, the app's link lines, ESP-IDF's own connect line.
NETWORK_NAME_PATTERNS = (
    re.compile(r'network: joining "([^"]*)"'),
    re.compile(r"\bwifi: (?:joining|connected to|wrong password for|unreachable) (.+?)\s*$"),
    re.compile(r"\bwifi:connected with (.+?), aid\b"),
)
TAP_TEXT_ANSWER = re.compile(r"(serial: tap-text: )(.*?)( tapped at | not shown)")
QR_URL = re.compile(r"serial: qr-url: (http://[0-9A-Za-z.:-]+)/#t=([0-9a-f]{32})")
HTTP_WAIT_S = 10
FIREWALL_HINT = ("maybe blocked by the Mac's firewall (allow the IDF Python's connections in System Settings > "
                 "Network > Firewall); else the board is not reachable from this Mac")
KEYBOARD_PAGE_KEYS = {"123", "#+=", "ABC"}  # ui_kit's keyboard's own labels (keyboard.cpp), not copy rows
COPY_TABLE = TOOLS.parent / "components" / "copy" / "include" / "copy" / "copy_table.inc"
COPY_TEXT = re.compile(r'"((?:[^"\\]|\\.)*)"')


def read_screen_words(path=COPY_TABLE):
    """Every Swedish, Chinese and English text of the copy table (every word on a screen comes from it) and the keyboard's page
    keys: the words a screen can show. Without the table, only the page keys."""
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return set(KEYBOARD_PAGE_KEYS)
    words = set(KEYBOARD_PAGE_KEYS)
    for line in lines:
        if line.startswith("COPY("):
            words.update(COPY_TEXT.findall(line))
    return words


class Redactor:
    """What the run prints: no Wi-Fi network name (learnt from every line read, then hidden as <ssid> on every line
    after) and no tap-text text that is not a screen word (<text>)."""

    def __init__(self, screen_words):
        self.screen_words = screen_words
        self.network_names = set()
        self.tokens = set()

    def learn(self, line):
        for pattern in NETWORK_NAME_PATTERNS:
            for name in pattern.findall(line):
                if name.strip():
                    self.network_names.add(name.strip())
        for _, token in QR_URL.findall(line):
            self.tokens.add(token)

    def hide_tokens(self, line):
        for token in self.tokens:
            line = line.replace(token, "<token>")
        return line

    def show_text(self, text):
        return text if text in self.screen_words and text not in self.network_names else "<text>"

    def redact(self, line):
        self.learn(line)
        line = TAP_TEXT_ANSWER.sub(lambda match: match.group(1) + self.show_text(match.group(2)) + match.group(3), line)
        for name in sorted(self.network_names, key=len, reverse=True):
            line = line.replace(name, "<ssid>")
        return self.hide_tokens(line).rstrip("\n")

    def label(self, step):
        """A step as the run prints it."""
        word, _, argument = step.partition(" ")
        if word == "type":
            return f"type <{len(argument)} characters>"
        if word == "tap-text":
            return f"tap-text {self.show_text(argument)}"
        return self.redact(step)


def read_tool(name):
    """A module from this folder, loaded by path: -I leaves this folder off sys.path."""
    spec = importlib.util.spec_from_file_location(name, TOOLS / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def find_main_checkout(repo_dir):
    """The main checkout's folder, through the repository's common git folder (so a linked worktree finds it too);
    repo_dir itself without git."""
    result = subprocess.run(["git", "-C", str(repo_dir), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                            capture_output=True, text=True, check=False,
                            env={k: v for k, v in os.environ.items() if k != "GIT_DIR"})
    return Path(result.stdout.strip()).parent if result.returncode == 0 else Path(repo_dir)


def find_env_path(repo_dir):
    """The main checkout's .env; None when there is none."""
    env_path = find_main_checkout(repo_dir) / ".env"
    return env_path if env_path.is_file() else None


def read_wifi_env(env_path):
    """(ssid, password) from .env, or an error text. The file must be readable by its owner only (mode 600)."""
    mode = stat.S_IMODE(env_path.stat().st_mode)
    if mode != 0o600:
        return None, f".env is mode {mode:o}, not 600: not read"
    values = {}
    for raw in env_path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, _, value = line.partition("=")
        value = value.strip()
        if value[:1] in ('"', "'") and value.endswith(value[0]) and len(value) >= 2:
            value = value[1:-1]
        values[key.strip()] = value
    if not values.get("WIFI_SSID"):
        return None, ".env has no WIFI_SSID"
    return (values["WIFI_SSID"], values.get("WIFI_PASSWORD", "")), None


def make_wifi_join_line(ssid, password):
    line = "wifi-join " + ssid.encode("utf-8").hex()
    if password:
        line += " " + password.encode("utf-8").hex()
    return line


class Session:
    """The board's serial link: every line read goes to the log, the ones that matter to the screen."""

    def __init__(self, link, log, out=sys.stdout, clock=time.monotonic, http_open=None):
        self.link, self.log, self.out, self.clock = link, log, out, clock
        self.http_open = http_open or (lambda request: urllib.request.urlopen(request, timeout=HTTP_WAIT_S))
        self.lines = []
        self.has_link = False
        self.failed_count = 0
        self.skipped_count = 0
        self.redactor = Redactor(read_screen_words())
        self.page = None  # (address, token) from the last qr-url answer

    def say(self, text):
        """text: already redacted (a step's label and an answer through self.redactor)."""
        text = self.redactor.redact(text)
        self.out.write(text + "\n")
        self.out.flush()
        self.log.write(f"-- {text}\n")

    def take(self, text):
        self.redactor.learn(text)
        found = QR_URL.search(text)
        if found:
            self.page = (found.group(1), found.group(2))
        text = self.redactor.hide_tokens(text)  # never in the log either
        self.log.write(text if text.endswith("\n") else text + "\n")
        self.lines.append(text)
        match = WIFI_LINE.search(text)
        if match:
            self.has_link = "connected" in match.groups()
        elif START_LINE in text or "reset reason:" in text:
            self.has_link = False
        if any(key in text for key in SHOWN_KEYS):
            self.out.write("   " + self.redactor.redact(text) + "\n")
            self.out.flush()

    def pump(self, seconds):
        end = self.clock() + seconds
        while self.clock() < end:
            raw = self.link.readline()
            if raw:
                self.take(raw.decode("utf-8", "replace"))

    def wait_for(self, needles, seconds, start=None):
        """The first line from start on holding one of needles, else None."""
        needles = (needles,) if isinstance(needles, str) else needles
        start = len(self.lines) if start is None else start
        end = self.clock() + seconds
        while True:
            for text in self.lines[start:]:
                if any(needle in text for needle in needles):
                    return text
            if self.clock() >= end:
                return None
            raw = self.link.readline()
            if raw:
                self.take(raw.decode("utf-8", "replace"))

    def send(self, command, logged_text=None):
        """logged_text: what the log shows instead of the command (a line with a secret in it)."""
        if logged_text is None and command.split(" ", 1)[0] in ("type", "tap-text"):
            logged_text = self.redactor.label(command)  # typed text could be a password; a tapped one a network's name
        self.log.write(f"-- sent: {command if logged_text is None else logged_text}\n")
        self.link.write((command + "\n").encode("utf-8"))

    def skip(self, step):
        self.skipped_count += 1
        self.say(f"{self.redactor.label(step)}: {SKIP_LINE}")

    def fail(self, step, why):
        self.failed_count += 1
        self.say(f"{self.redactor.label(step)}: failed: {self.redactor.redact(why)}")

    def wait_for_start(self, seconds=START_WAIT_S, start=None):
        found = self.wait_for((START_LINE, "before the display started"), seconds, start)
        if found is None:
            return False
        if "before the display started" in found:
            self.say("the board waits 30 min before its display (crashes before the display)")
            return True
        # The boot screen shows first: a tap now would land on it, so wait for HOME or the Wi-Fi list.
        mark = 0 if start is None else start
        ended = self.wait_for(BOOT_ENDS + (SAFE_START,), BOOT_WAIT_S, mark)
        if ended is None:
            self.say(f"the boot screen did not hand over within {BOOT_WAIT_S} s")
            return False
        if SAFE_START in ended:
            self.say("safe start: the boot screen stays")
            return True
        self.pump(BOOT_SETTLE_S)
        self.say("boot: " + ("HOME shows" if BOOT_ENDS[0] in ended else "the Wi-Fi list shows"))
        return True

    def run_command(self, step):
        """A serial command: sent, then its answer waited for. False when it failed."""
        word = step.split(" ", 1)[0]
        mark = len(self.lines)
        self.send(step)
        wait_s = ANSWER_WAIT_S + 0.3 * len(step)
        if word == "log-dump":
            answer = self.wait_for((DUMP_END, "not a command"), RESTART_WAIT_S, mark)
        else:
            answer = self.wait_for((f"serial: {word}:", "serial: not a command", "line dropped"), wait_s, mark)
        if answer is None:
            self.fail(step, "no answer")
            return False
        if "not a command" in answer or "line dropped" in answer or any(text in answer for text in FAILED_ANSWERS):
            self.fail(step, answer.strip())
            return False
        self.say(f"{self.redactor.label(step)}: {self.redactor.redact(answer.strip())}")
        if "restarting" in answer and not self.wait_for_start(RESTART_WAIT_S, mark):
            self.fail(step, "no start after the restart")
            return False
        return True

    def run_step(self, step, repo_dir):
        """False stops the run."""
        word, _, argument = step.partition(" ")
        if word in ("watch", "watch-net", "wifi-wait"):
            try:
                seconds = float(argument)
            except ValueError:
                self.fail(step, "needs seconds")
                return False
        if word in NET_STEPS and not self.has_link:
            self.skip(step)
            return True
        if word in ("watch", "watch-net"):
            self.say(f"{self.redactor.label(step)}: watching")
            self.pump(seconds)
            return True
        if word == "wifi-wait":
            if self.has_link or self.wait_for(LINK_UP, seconds) is not None:
                self.say(f"{self.redactor.label(step)}: network: connected")
            else:
                self.skip(step)
            return True
        if word in ("http-get", "http-post"):
            return self.run_http(step, word, argument, repo_dir)
        if word == "wifi-join":
            return self.run_wifi_join(step, repo_dir)
        if word == "crash":
            mark = len(self.lines)
            self.send(step)
            if not self.wait_for_start(RESTART_WAIT_S, mark):
                self.fail(step, "no start after the crash")
                return False
            self.say(f"{self.redactor.label(step)}: the board started again")
            return True
        return self.run_command(step)

    def request(self, method, path, token, body=None):
        """(status, content type, size) of one request to the page server; raises OSError when nothing answers."""
        headers = {"X-Setup-Token": token} if token else {}
        if body is not None:
            headers["Content-Type"] = "application/json"
        request = urllib.request.Request(self.page[0] + path, data=body, method=method, headers=headers)
        try:
            with self.http_open(request) as response:
                return response.status, response.headers.get("Content-Type", ""), len(response.read())
        except urllib.error.HTTPError as error:
            return error.code, error.headers.get("Content-Type", "") if error.headers else "", len(error.read() or b"")

    def run_http(self, step, word, argument, repo_dir):
        """http-get <path> or http-post <path> @<file>, from this Mac to the address qr-url printed."""
        path, _, file_arg = argument.partition(" ")
        if not path.startswith("/"):
            self.fail(step, "needs a path starting with /")
            return False
        if self.page is None:
            self.fail(step, "no address yet: a qr-url step first")
            return False
        body = None
        if word == "http-post":
            if not file_arg.startswith("@"):
                self.fail(step, "needs @<file>")
                return False
            file_path = Path(file_arg[1:])
            file_path = file_path if file_path.is_absolute() else Path(repo_dir) / file_path
            try:
                body = file_path.read_bytes()
            except OSError as error:
                self.fail(step, f"cannot read {file_arg[1:]}: {error.strerror}")
                return False
        try:
            status, kind, size = self.request("POST" if body is not None else "GET", path, self.page[1], body)
            unsigned = self.request("GET", path, "")[0] if body is None else None
        except OSError as error:
            reason = getattr(error, "reason", error)
            self.fail(step, f"no answer: {FIREWALL_HINT} ({reason})")
            return False
        shown = f"{self.redactor.label(step)}: {status} {kind or '-'} {size} B"
        if unsigned is not None:
            shown += f"; without the token {unsigned}"
        if status != 200 or (unsigned is not None and unsigned != 403):
            self.fail(step, shown.split(": ", 1)[1])
            return False
        self.say(shown)
        return True

    def run_wifi_join(self, step, repo_dir):
        env_path = find_env_path(repo_dir)
        if env_path is None:
            self.fail(step, "no .env in the main checkout")
            return False
        credentials, error = read_wifi_env(env_path)
        if error:
            self.fail(step, error)
            return False
        mark = len(self.lines)
        self.send(make_wifi_join_line(*credentials), logged_text="wifi-join (from .env, not shown)")
        answer = self.wait_for(("serial: wifi-join:", "serial: not a command"), ANSWER_WAIT_S, mark)
        if answer is None or "joining" not in answer:
            self.fail(step, (answer or "no answer").strip())
            return False
        self.say(f"{self.redactor.label(step)}: joining the network in .env")
        return True

    def run(self, steps, repo_dir):
        if not self.wait_for_start():
            self.fail("start", f"no `app started` within {START_WAIT_S} s")
            return 1
        self.pump(1.0)  # the first screen settles
        for step in steps:
            if not self.run_step(step, repo_dir):
                break
        self.say(f"device_run: {len(steps)} steps, {self.skipped_count} skipped, {self.failed_count} failed")
        return 1 if self.failed_count else 0


def open_link(port):
    import serial  # the IDF Python has pyserial; the host tests never get here

    link = serial.Serial()
    link.port, link.baudrate, link.timeout = port, 115200, 0.2
    link.dtr = False
    link.rts = False  # set before open: no auto-reset (macOS restarts the board anyway)
    link.open()
    return link


def get_log_path(repo_dir):
    """<main checkout>/firmware/build/device-out/run.log (git-ignored, as tools/shared_build_dir.sh)."""
    main_checkout = find_main_checkout(repo_dir)
    log_dir = (main_checkout / "firmware" if main_checkout != Path(repo_dir) else main_checkout) / "build" / "device-out"
    log_dir.mkdir(parents=True, exist_ok=True)
    return log_dir / "run.log"


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--port", required=True)
    parser.add_argument("--log", help="the whole log's file (default: <main checkout>/firmware/build/device-out/run.log)")
    parser.add_argument("steps", nargs="*")
    args = parser.parse_args(argv)
    repo_dir = TOOLS.parent
    device_lock = read_tool("device_lock")
    device_lock.require_project_port(args.port)
    held = contextlib.nullcontext() if os.environ.get("DEVICE_LOCK_HELD") else device_lock.hold(args.port,
                                                                                                "device_run.py")
    log_path = Path(args.log) if args.log else get_log_path(repo_dir)
    log_path.parent.mkdir(parents=True, exist_ok=True)
    with held, open(os.open(log_path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w", encoding="utf-8") as log:
        os.chmod(log_path, 0o600)  # also a log made earlier
        link = open_link(args.port)
        with link:
            code = Session(link, log).run(args.steps, repo_dir)
    print(f"device_run: the whole log is {log_path}")
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
