#!/usr/bin/env python3
"""tools/device_run.py on a fake port (a board that answers some commands), run by tools/test-host.sh:
  python3 -I tools/tests/tools/device_run_test.py"""
import importlib.util
import io
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent.parent  # firmware/
spec = importlib.util.spec_from_file_location("device_run", ROOT / "tools" / "device_run.py")
device_run = importlib.util.module_from_spec(spec)
spec.loader.exec_module(device_run)

BOOT = ["I (973) app: reset reason: power on, crashes in a row 0", "I (1322) app: app started; free heap 5439876",
        "I (10924) app: boot: home"]


class FakeClock:
    def __init__(self):
        self.now_s = 0.0

    def __call__(self):
        return self.now_s


class FakeLink:
    """Lines come one per readline; with none waiting a read times out (0.2 s on the fake clock). answers: what the
    board says back to a line it is sent."""

    def __init__(self, clock, lines, answers):
        self.clock, self.waiting, self.answers, self.written = clock, list(lines), answers, []  # copies

    def readline(self):
        if self.waiting:
            return (self.waiting.pop(0) + "\n").encode()
        self.clock.now_s += 0.2
        return b""

    def write(self, data):
        line = data.decode().rstrip("\n")
        self.written.append(line)
        self.waiting.extend(self.answers.get(line, []))


def run_fake(steps, answers, lines=BOOT):
    clock = FakeClock()
    link = FakeLink(clock, lines, answers)
    out, log = io.StringIO(), io.StringIO()
    code = device_run.Session(link, log, out, clock).run(steps, ROOT)
    return code, out.getvalue(), link, clock


failures = []


def check(name, condition, detail=""):
    if not condition:
        failures.append(f"{name}: {detail}")


def test_refresh_skipped_without_a_link():
    name = "without a link, refresh is skipped and the next step runs"
    answers = {"tap 240 400": ["I (5000) app: serial: tap: tapped at 240,400"]}
    code, out, link, _ = run_fake(["refresh", "tap 240 400"], answers)
    check(name, code == 0, f"exit {code}\n{out}")
    check(name, f"refresh: {device_run.SKIP_LINE}" in out, out)
    check(name, link.written == ["tap 240 400"], f"sent {link.written}")
    check(name, "tap 240 400: I (5000) app: serial: tap: tapped at 240,400" in out, out)
    # With a link the command goes out.
    connected = BOOT + ["I (4000) network: connected, address 192.168.1.40"]
    code, out, link, _ = run_fake(["refresh"], {"refresh": ["I (5100) app: serial: refresh: asked"]}, connected)
    check(name, code == 0 and link.written == ["refresh"], f"with a link: {link.written}\n{out}")


def test_wifi_wait_times_out():
    name = "wifi-wait times out with the skip line"
    lines = BOOT + ["I (2000) app: wifi: joining Hemma", "I (9000) app: wifi: unreachable Hemma"]
    code, out, link, clock = run_fake(["wifi-wait 5", "watch-net 30", "watch 2"], {}, lines)
    check(name, code == 0, f"exit {code}\n{out}")
    check(name, f"wifi-wait 5: {device_run.SKIP_LINE}" in out, out)
    check(name, f"watch-net 30: {device_run.SKIP_LINE}" in out, out)
    check(name, "watch 2: watching" in out, out)
    check(name, 7 <= clock.now_s <= 12, f"took {clock.now_s} s on the fake clock")
    check(name, not link.written, f"sent {link.written}")
    # A link that comes up in time.
    code, out, _, _ = run_fake(["wifi-wait 5"], {}, BOOT + ["I (2000) network: connected, address 192.168.1.40"])
    check(name, "wifi-wait 5: network: connected" in out, out)
    # A link that drops again: the network steps are skipped.
    dropped = BOOT + ["I (2000) network: connected, address 192.168.1.40", "I (3000) network: disconnected, reason 8"]
    code, out, link, _ = run_fake(["watch 1", "refresh"], {}, dropped)
    check(name, f"refresh: {device_run.SKIP_LINE}" in out and not link.written, out)


def test_network_names_not_shown():
    name = "network names are shown as <ssid>, the run's log keeps them"
    lines = BOOT + ['I (2000) network: joining "Min Hemma"', "I (2001) app: wifi: joining Min Hemma",
                    "I (3000) network: connected, address 192.168.1.40", "I (3001) app: wifi: connected to Min Hemma",
                    "I (3002) network: scan done: 3 networks"]
    clock = FakeClock()
    link = FakeLink(clock, lines, {})
    out, log = io.StringIO(), io.StringIO()
    code = device_run.Session(link, log, out, clock).run(["wifi-wait 5", "watch 1"], ROOT)
    shown = out.getvalue()
    check(name, code == 0, shown)
    check(name, "Hemma" not in shown, shown)
    check(name, 'network: joining "<ssid>"' in shown and "app: wifi: connected to <ssid>" in shown, shown)
    check(name, "network: connected, address 192.168.1.40" in shown and "scan done: 3 networks" in shown, shown)
    check(name, "wifi-wait 5: network: connected" in shown, shown)
    check(name, "Min Hemma" in log.getvalue(), "the run's own log lost the name")


def test_crash_waits_for_the_next_start():
    name = "crash waits for the next start, not the memory line after the last one"
    crashed = ["E (2644) serial: crash: a deliberate panic (test command)", "I (1103) app: reset reason: panic",
               "I (1596) app: app started; free heap 4753712", "I (11000) app: boot: home"]
    clock = FakeClock()
    # The start's memory line comes only after the step was sent.
    link = FakeLink(clock, BOOT, {"crash": ["I (1324) app: memory app started: internal free 134011"] + crashed})
    out, log = io.StringIO(), io.StringIO()
    code = device_run.Session(link, log, out, clock).run(["crash"], ROOT)
    check(name, code == 0 and "crash: the board started again" in out.getvalue(), out.getvalue())
    check(name, "reset reason: panic" in out.getvalue().split("crash: the board started again")[0], out.getvalue())


def test_log_dump_waits_for_its_end():
    name = "log-dump waits for the firmware's last dump line"
    dump = ["I (0) app: setup step language", "log-dump: event log, oldest first",
            "up 0d00:00:00            boot         boot reset=power on fw=e58fd77 crashes=0",
            "log-dump: 1 records in flash", "log-dump: waiting in RAM, 0 records", "log-dump: end"]
    answers = {"log-dump": dump, "tap 1 1": ["I (9000) app: serial: tap: tapped at 1,1"]}
    code, out, link, clock = run_fake(["log-dump", "tap 1 1"], answers)
    check(name, code == 0 and link.written == ["log-dump", "tap 1 1"], f"exit {code}, sent {link.written}\n{out}")
    check(name, "log-dump: log-dump: end" in out, out)
    check(name, "   log-dump: 1 records in flash" in out, out)
    check(name, clock.now_s < 5, f"took {clock.now_s} s: it waited for a line that never comes")


def use_sample_copy_table():
    """The copy table (components/copy, Task 4) is not there yet, and its words will change: a sample table of the words
    this test taps and looks for."""
    table = tempfile.NamedTemporaryFile("w", suffix=".inc", delete=False, encoding="utf-8")
    table.write('COPY(language_name, "Svenska", "Swedish", "Fortsätt")\nCOPY(digits, "123", "", "")\n')
    table.close()
    device_run.read_screen_words.__defaults__ = (Path(table.name),)
    return table.name


def test_log_never_holds_typed_text():
    name = "run.log's sent lines never hold typed text, and the log file is mode 600"
    clock = FakeClock()
    link = FakeLink(clock, BOOT, {"type hemligt1": ["I (5200) app: serial: type: 8 letters typed"]})
    out, log = io.StringIO(), io.StringIO()
    device_run.Session(link, log, out, clock).run(["watch 1", "type hemligt1"], ROOT)
    check(name, "hemligt" not in log.getvalue() and "-- sent: type <8 characters>" in log.getvalue(), log.getvalue())
    path = Path(tempfile.mkdtemp()) / "run.log"
    path.write_text("old", encoding="utf-8")
    path.chmod(0o644)
    old_run = device_run.Session.run
    device_run.Session.run = lambda self, steps, repo: 0
    device_run.open_link = lambda port: contextlib_null()
    try:
        device_run.main(["--port", "/dev/cu.usbserial-16", "--log", str(path)])
    finally:
        device_run.Session.run = old_run
    check(name, (path.stat().st_mode & 0o777) == 0o600, oct(path.stat().st_mode))


def test_other_ports_are_refused():
    name = "device_run.py refuses a port that is not /dev/cu.usbserial-16"
    try:
        device_run.main(["--port", "/dev/cu.usbserial-99999", "watch 1"])
        check(name, False, "accepted")
    except SystemExit as stop:
        check(name, stop.code == 1, f"exit {stop.code}")


def contextlib_null():
    import contextlib
    return contextlib.nullcontext()


def test_redaction_on_every_path():
    name = "no network name or typed text on any printed path"
    sample_table = use_sample_copy_table()
    lines = BOOT + ["I (2000) wifi:connected with Min Hemma, aid = 1, channel 6, BW20, bssid = 00:11:22:33:44:55",
                    "prev 0d00:00:42          crash_line   I wifi:connected with Gästnät, aid = 2, channel 1",
                    "I (3000) app: setup step wifi_list"]
    answers = {"tap-text Svenska": ["I (5000) app: serial: tap-text: Svenska tapped at 223,107"],
               "tap-text Min Hemma": ["I (5100) app: serial: tap-text: Min Hemma tapped at 211,117"],
               "type hemligt1": ["I (5200) app: serial: type: 8 letters typed"],
               "tap-text Grannens": ["I (5300) app: serial: tap-text: Grannens not shown"]}
    steps = ["watch 1", "tap-text Svenska", "tap-text Min Hemma", "type hemligt1", "tap-text Grannens"]
    code, out, link, _ = run_fake(steps, answers, lines)
    check(name, code == 1 and link.written == steps[1:], f"exit {code}, sent {link.written}\n{out}")
    for secret in ("Min Hemma", "Gästnät", "hemligt", "Grannens"):
        check(name, secret not in out, f"{secret!r} shown:\n{out}")
    check(name, "crash_line   I wifi:connected with <ssid>, aid = 2" in out, out)
    check(name, "tap-text Svenska: I (5000) app: serial: tap-text: Svenska tapped at 223,107" in out, out)
    check(name, "tap-text <text>: I (5100) app: serial: tap-text: <text> tapped at 211,117" in out, out)
    check(name, "type <8 characters>: I (5200) app: serial: type: 8 letters typed" in out, out)
    check(name, "tap-text <text>: failed: I (5300) app: serial: tap-text: <text> not shown" in out, out)
    redactor = device_run.Redactor({"Svenska"})
    redactor.learn("I (1) network: joining \"Svenska\"")  # a network named like a screen word stays hidden
    check(name, redactor.label("tap-text Svenska") == "tap-text <text>", redactor.label("tap-text Svenska"))
    check(name, "Fortsätt" in device_run.read_screen_words() and "123" in device_run.read_screen_words(),
          "the copy table's words were not read")
    os.unlink(sample_table)


def test_steps_wait_for_the_boot_screen():
    started = BOOT[:2] + ["I (1400) app: boot: network searching"]
    answers = {"memory": ["I (5000) app: serial: memory: ok"]}
    code, out, link, _ = run_fake(["memory"], answers, started + ["I (16000) app: boot: home"])
    check("the step runs once the boot screen hands over", code == 0 and link.written == ["memory"], out)
    check("the run says HOME shows", "boot: HOME shows" in out, out)
    code, out, link, _ = run_fake(["memory"], answers, started + ["I (16000) app: boot: wifi setup"])
    check("the Wi-Fi list counts too", code == 0 and "boot: the Wi-Fi list shows" in out, out)
    code, out, link, clock = run_fake(["memory"], answers, started)
    check("a boot screen that never hands over stops the run", code == 1 and link.written == [], out)
    check("it waited the boot screen's limit", clock.now_s >= device_run.BOOT_WAIT_S, str(clock.now_s))
    code, out, link, clock = run_fake(["memory"], answers, BOOT[:2] + ["I (1500) app: safe start"])
    check("a safe start's steps run on its boot screen", code == 0 and link.written == ["memory"], out)
    check("a safe start does not wait", clock.now_s < device_run.BOOT_WAIT_S, str(clock.now_s))


def test_failed_step_stops_the_run():
    answers = {"tap-text Nope": ["I (5000) app: serial: tap-text: Nope not shown"]}
    code, out, link, _ = run_fake(["tap-text Nope", "tap 1 1"], answers)
    check("a text not shown stops the run", code == 1 and link.written == ["tap-text Nope"], out)


TOKEN = "00112233445566778899aabbccddeeff"
CONNECTED = BOOT + ["I (4000) network: connected, address 192.168.1.40"]
QR_ANSWER = {"qr-url": [f"serial: qr-url: http://192.168.1.40/#t={TOKEN}"]}


class FakeResponse:
    def __init__(self, status, body=b"{}", kind="application/json"):
        self.status, self.body, self.headers = status, body, {"Content-Type": kind}

    def read(self):
        return self.body

    def __enter__(self):
        return self

    def __exit__(self, *args):
        return False


def run_http(steps, http_open):
    clock = FakeClock()
    link = FakeLink(clock, CONNECTED, QR_ANSWER)
    out, log = io.StringIO(), io.StringIO()
    code = device_run.Session(link, log, out, clock, http_open).run(steps, ROOT)
    return code, out.getvalue(), log.getvalue()


def test_http_steps_use_the_token_and_never_show_it():
    name = "http-get and http-post use qr-url's address and token, and neither output nor log shows the token"
    asked = []

    def http_open(request):
        asked.append((request.get_method(), request.full_url, request.get_header("X-setup-token"), request.data))
        if not request.get_header("X-setup-token"):
            raise device_run.urllib.error.HTTPError(request.full_url, 403, "Forbidden", {}, io.BytesIO(b"{}"))
        return FakeResponse(200, b'{"v":1}')

    body_file = tempfile.NamedTemporaryFile(suffix=".json", delete=False)
    body_file.write(b'{"exercise":"Squat"}')
    body_file.close()
    post = f"http-post /api/sets @{body_file.name}"
    steps = ["qr-url", "http-get /api/state", post]
    try:
        code, out, log = run_http(steps, http_open)
    finally:
        os.unlink(body_file.name)
    check(name, code == 0, out)
    check(name, TOKEN not in out and TOKEN not in log, "the token was shown or logged")
    check(name, "qr-url: serial: qr-url: http://192.168.1.40/#t=<token>" in out, out)
    check(name, "http-get /api/state: 200 application/json 7 B; without the token 403" in out, out)
    check(name, f"{post}: 200 application/json 7 B" in out, out)
    check(name, asked[0] == ("GET", "http://192.168.1.40/api/state", TOKEN, None), f"asked {asked}")
    check(name, asked[1][2] is None, f"the second GET had a token: {asked}")
    check(name, asked[2][0] == "POST" and b"Squat" in asked[2][3], f"posted {asked[2]}")


def test_http_without_an_answer_says_firewall_first():
    name = "a request without an answer is reported as maybe the Mac's firewall first"

    def http_open(request):
        raise device_run.urllib.error.URLError("timed out")

    code, out, _ = run_http(["qr-url", "http-get /api/state"], http_open)
    check(name, code == 1 and "failed: no answer: maybe blocked by the Mac's firewall" in out, out)
    code, out, _ = run_http(["http-get /api/state"], http_open)
    check(name, code == 1 and "a qr-url step first" in out, out)


def test_http_with_a_wrong_status_fails():
    def http_open(request):
        return FakeResponse(200)  # the page answers 200 even without the token: wrong

    code, out, _ = run_http(["qr-url", "http-get /api/state"], http_open)
    check("a GET without the token must be 403", code == 1 and "without the token 200" in out, out)


def git(*args, cwd):
    subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True,
                   env={**{k: v for k, v in os.environ.items() if k != "GIT_DIR"}, "GIT_AUTHOR_NAME": "t",
                        "GIT_AUTHOR_EMAIL": "t@example.invalid", "GIT_COMMITTER_NAME": "t",
                        "GIT_COMMITTER_EMAIL": "t@example.invalid"})


def test_env_from_a_linked_worktree():
    name = "the optional .env is found from a linked worktree"
    with tempfile.TemporaryDirectory() as folder:
        main = Path(folder) / "main"
        main.mkdir()
        git("init", "-q", cwd=main)
        (main / "README").write_text("x\n")
        git("add", "README", cwd=main)
        git("commit", "-qm", "x", cwd=main)
        worktree = Path(folder) / "linked"
        git("worktree", "add", "-q", str(worktree), cwd=main)
        check(name, device_run.find_env_path(worktree) is None, "found a .env where there is none")
        env_path = main / ".env"
        env_path.write_text('WIFI_SSID="Min Nät"\nWIFI_PASSWORD=secret pass\n')
        env_path.chmod(0o644)
        found = device_run.find_env_path(worktree)
        check(name, found is not None and found.resolve() == env_path.resolve(), f"found {found}")
        credentials, error = device_run.read_wifi_env(found)
        check(name, credentials is None and "600" in (error or ""), "a .env others can read was read")
        env_path.chmod(0o600)
        credentials, error = device_run.read_wifi_env(found)
        check(name, credentials == ("Min Nät", "secret pass") and error is None, f"{credentials} {error}")
        line = device_run.make_wifi_join_line(*credentials)
        check(name, line == "wifi-join " + "Min Nät".encode().hex() + " " + "secret pass".encode().hex(), line)
        # The session sends it, and neither the screen nor the log shows the values.
        clock = FakeClock()
        link = FakeLink(clock, BOOT, {line: ["I (5000) app: serial: wifi-join: joining"]})
        out, log = io.StringIO(), io.StringIO()
        code = device_run.Session(link, log, out, clock).run(["wifi-join"], worktree)
        shown = out.getvalue() + log.getvalue()
        check(name, code == 0 and link.written == [line], f"exit {code}, sent {link.written}\n{out.getvalue()}")
        check(name, "secret" not in shown and "Min" not in shown and credentials[1].encode().hex() not in shown,
              "the password or the network reached the output or the log")


def main():
    test_refresh_skipped_without_a_link()
    test_wifi_wait_times_out()
    test_network_names_not_shown()
    test_crash_waits_for_the_next_start()
    test_log_dump_waits_for_its_end()
    test_redaction_on_every_path()
    test_log_never_holds_typed_text()
    test_other_ports_are_refused()
    test_failed_step_stops_the_run()
    test_steps_wait_for_the_boot_screen()
    test_env_from_a_linked_worktree()
    test_http_steps_use_the_token_and_never_show_it()
    test_http_without_an_answer_says_firewall_first()
    test_http_with_a_wrong_status_fails()
    for failure in failures:
        print(f"device_run_test: {failure}", file=sys.stderr)
    if failures:
        return 1
    print("device_run_test ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
