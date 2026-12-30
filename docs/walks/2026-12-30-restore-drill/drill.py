#!/usr/bin/env python3
"""Restore drill driver: acts as the web app (cookie), the board (device token, journal model) and an MCP client.

State (tokens, cookies, the board's journal) lives in ../state (0700). Never prints a secret.
Usage: DRILL_STATE=<0700 dir> drill.py <base_url> <command> [args]
Commands: setup (needs <state>/setup_token, the server's WORKOUTD_SETUP_TOKEN), populate, snapshot <name>, bookkeeping,
real-change, change, board-sync, verify <before> <name>, board-view-diff [--expect-none], web-pending, mcp-check,
device-check; for the change-log drill (2026-12-31): restore <copy> [flags…] (DRILL_BIN, DRILL_DATA), verify-full <snap>,
security-check, crash-loop, crash-check.
Used by docs/walks/2026-12-30-restore-drill.md. Only against a throwaway server, never port 8787.
"""
import hashlib
import http.cookiejar
import json
import os
import random
import secrets
import sqlite3
import subprocess
import sys
import time
import urllib.error
import urllib.request

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
STATE = os.environ["DRILL_STATE"]
os.umask(0o077)
BASE = sys.argv[1].rstrip("/")

SEED = {r["data"].get("name") or r["kind"]: r["id"] for r in json.load(open(
    os.path.join(REPO, "protocol", "seed.json")))["records"]}
SEED_REC = {r["id"]: r for r in json.load(open(
    os.path.join(REPO, "protocol", "seed.json")))["records"]}
EX = [SEED[n] for n in ["Front squats", "Bench press", "Bent-over rows", "Biceps curls", "Shoulder press",
                        "Deadlifts", "Lateral raises", "Skull crushers"]]
ROUTINE_A, ROUTINE_B = SEED["Routine A"], SEED["Routine B"]
SETTINGS_ID = SEED["settings"]
HA_SETTINGS_ID = SEED["ha_settings"]
ROTATION_ID = SEED["rotation"]


def sp(name):
    return os.path.join(STATE, name)


def load(name, default=None):
    try:
        return json.load(open(sp(name)))
    except FileNotFoundError:
        return default


def save(name, obj):
    with open(sp(name), "w") as f:
        json.dump(obj, f, indent=1, sort_keys=True)


def now_ms():
    return int(time.time() * 1000)


def hex32():
    return secrets.token_hex(16)


jar = http.cookiejar.LWPCookieJar(sp("cookies"))
if os.path.exists(sp("cookies")):
    jar.load(ignore_discard=True, ignore_expires=True)
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))


def req(method, path, body=None, auth=None, ctype="application/json", raw=False, cookie=True, headers=None):
    data = None
    if body is not None:
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
    r = urllib.request.Request(BASE + path, data=data, method=method)
    if data is not None:
        r.add_header("content-type", ctype)
    if auth:
        r.add_header("authorization", "Bearer " + auth)
    for k, v in (headers or {}).items():
        r.add_header(k, v)
    op = opener if (cookie and not auth) else urllib.request.build_opener()
    try:
        with op.open(r, timeout=30) as resp:
            out = resp.read()
            status = resp.status
    except urllib.error.HTTPError as e:
        out = e.read()
        status = e.code
    if cookie and not auth:
        jar.save(ignore_discard=True, ignore_expires=True)
    if raw:
        return status, out
    try:
        return status, json.loads(out) if out else None
    except ValueError:
        return status, out.decode(errors="replace")


def ok(status, body, what):
    if status >= 300:
        raise SystemExit(f"{what}: HTTP {status} {body}")
    return body


def secret(name):
    return open(sp(name)).read().strip()


# ---------------------------------------------------------------- web


def web_records(records):
    s, b = req("POST", "/api/v1/records", {"records": records})
    return ok(s, b, "web write")


def web_all():
    """Every record, as the web reads them (pull from 0)."""
    out, since = {}, 0
    while True:
        s, b = req("GET", f"/api/v1/changes?since={since}&limit=500")
        ok(s, b, "changes")
        for r in b["records"]:
            out[r["id"]] = r
        since = b["next"]
        if not b["more"]:
            return out, b["db_id"]


def held(rid):
    recs, _ = web_all()
    return recs.get(rid)


def web_edit(rid, mutate=None, hidden=None):
    r = held(rid)
    data = dict(r["data"]) if r else {}
    if mutate:
        mutate(data)
    rec = {"id": rid, "kind": r["kind"], "hidden": r["hidden"] if hidden is None else hidden, "data": data,
           "base_change_no": r["change_no"]}
    return web_records([rec])["records"][0]


def fake_jpeg(seed, size):
    rnd = random.Random(seed)
    body = bytes(rnd.getrandbits(8) for _ in range(size))
    return b"\xff\xd8\xff\xe0" + body + b"\xff\xd9"


def upload_picture(seed, size=20000):
    pic = fake_jpeg(seed, size)
    s, b = req("POST", "/api/v1/pictures", pic, ctype="image/jpeg")
    ok(s, b, "picture")
    pics = load("pictures.json", {})
    pics[b["picture_id"]] = hashlib.sha256(pic).hexdigest()
    save("pictures.json", pics)
    return b["picture_id"]


def web_session(day, routine, sets):
    """A web-logged session with its sets (new records, base 0). Returns ids."""
    sid = hex32()
    t = now_ms()
    recs = [{"id": sid, "kind": "session", "hidden": False, "base_change_no": 0,
             "data": {"routine_id": routine, "variant": 1, "started_at_ms": t, "day": day}}]
    ids = [sid]
    for i, (ex, w, reps) in enumerate(sets):
        setid = hex32()
        ids.append(setid)
        recs.append({"id": setid, "kind": "set", "hidden": False, "base_change_no": 0,
                     "data": {"session_id": sid, "exercise_id": ex, "set_no": i + 1, "weight_g": w, "reps": reps,
                              "logged_at_ms": t + i * 1000}})
    web_records(recs)
    return ids


# ---------------------------------------------------------------- board (journal model of firmware/components)


class Board:
    """The firmware's journal and sync rules: own records kept forever (append-only, never dropped after an ack),
    marks {ack, db_id, cursor}; another db_id -> marks {0, new, 0}, the whole journal again, pull from 0."""

    def __init__(self):
        self.st = load("board.json") or {"writer": None, "next_seq": 1, "counter": 1, "marks": {"ack": 0, "db": "", "since": 0},
                                         "own": [], "pulled": {}}

    def save(self):
        save("board.json", self.st)

    @property
    def token(self):
        return secret("device_token")

    def new_id(self):
        rid = self.st["writer"][:16] + "%016x" % self.st["counter"]
        self.st["counter"] += 1
        return rid

    def write(self, kind, data, rid=None, hidden=False, at=None):
        at = at if at is not None else now_ms()
        # strictly increasing per writer per record
        prev = [r for r in self.st["own"] if r["id"] == rid] if rid else []
        if prev and at <= prev[-1]["changed_at_ms"]:
            at = prev[-1]["changed_at_ms"] + 1
        rec = {"id": rid or self.new_id(), "kind": kind, "changed_at_ms": at, "approx": False,
               "writer": self.st["writer"], "seq": self.st["next_seq"], "hidden": hidden, "data": data}
        self.st["next_seq"] += 1
        self.st["own"].append(rec)
        return rec

    def outbox(self):
        return [r for r in self.st["own"] if r["seq"] > self.st["marks"]["ack"]]

    def sync(self, log=print):
        """One sync cycle: push the outbox in batches of 50, then pull. Returns counts."""
        counts = {"pushed": 0, "stored": 0, "kept": 0, "pulled": 0, "db_changes": 0}
        db_changes_in_cycle = 0
        while True:
            restart = False
            while self.outbox():
                batch = self.outbox()[:50]
                s, b = req("POST", "/api/v1/sync", {"writer": self.st["writer"], "sent_at_ms": now_ms(), "records": batch},
                           auth=self.token)
                ok(s, b, "board push")
                known = self.st["marks"]["db"]
                if b["db_id"] and known and b["db_id"] != known:
                    db_changes_in_cycle += 1
                    counts["db_changes"] += 1
                    if db_changes_in_cycle >= 2:
                        raise SystemExit("db_id_unstable")
                    log(f"board: server database changed (push reply): sending everything again ({len(self.st['own'])} own records)")
                    self.st["marks"] = {"ack": 0, "db": b["db_id"], "since": 0}
                    continue
                counts["pushed"] += len(batch)
                counts["stored"] += b["stored"]
                counts["kept"] += b["kept"]
                self.st["marks"]["ack"] = batch[-1]["seq"]
                self.st["marks"]["db"] = b["db_id"] or known
            # pull
            while True:
                since = self.st["marks"]["since"]
                s, b = req("GET", f"/api/v1/changes?since={since}&limit=100&exclude_writer={self.st['writer']}",
                           auth=self.token)
                ok(s, b, "board pull")
                known = self.st["marks"]["db"]
                if b["db_id"] and known and b["db_id"] != known:
                    db_changes_in_cycle += 1
                    counts["db_changes"] += 1
                    if db_changes_in_cycle >= 2:
                        raise SystemExit("db_id_unstable")
                    log(f"board: server database changed (pull reply): sending everything again ({len(self.st['own'])} own records)")
                    self.st["marks"] = {"ack": 0, "db": b["db_id"], "since": 0}
                    restart = True
                    break
                for r in b["records"]:
                    old = self.st["pulled"].get(r["id"])
                    if old is None or wins(r, old):
                        self.st["pulled"][r["id"]] = r
                counts["pulled"] += len(b["records"])
                self.st["marks"]["since"] = b["next"]
                self.st["marks"]["db"] = b["db_id"] or known
                if not b["more"]:
                    break
            if not restart:
                break
        self.save()
        return counts

    def view(self):
        """The board's training store: the newest version of every record it holds (own and pulled), by R9."""
        out = {}
        for r in list(self.st["pulled"].values()) + self.st["own"]:
            o = out.get(r["id"])
            if o is None or wins(r, o):
                out[r["id"]] = r
        return out


def wins(a, b):
    """R9: does version a beat stored version b."""
    if a["changed_at_ms"] != b["changed_at_ms"]:
        return a["changed_at_ms"] > b["changed_at_ms"]
    if a["approx"] != b["approx"]:
        return not a["approx"]
    return a["writer"] > b["writer"]


# ---------------------------------------------------------------- MCP


def mcp(tool, args, rid=1):
    body = {"jsonrpc": "2.0", "id": rid, "method": "tools/call", "params": {"name": tool, "arguments": args}}
    s, b = req("POST", "/mcp", body, auth=secret("mcp_token"), headers={"mcp-protocol-version": "2025-11-25"})
    return s, b


def mcp_ok(tool, args):
    s, b = mcp(tool, args)
    if s != 200 or "result" not in b or b["result"].get("isError"):
        raise SystemExit(f"mcp {tool}: {s} {json.dumps(b)[:400]}")
    return b["result"]["structuredContent"]


# ---------------------------------------------------------------- commands


def cmd_setup():
    tok = open(sp("setup_token")).read().strip()
    pw = secrets.token_urlsafe(12)
    open(sp("owner_password"), "w").write(pw)
    ok(*req("POST", "/api/v1/setup", {"username": "owner", "password": pw, "setup_token": tok}), "setup")
    gpw = secrets.token_urlsafe(12)
    open(sp("guest_password"), "w").write(gpw)
    ok(*req("POST", "/api/v1/accounts", {"username": "guest", "password": gpw}), "account guest")
    s, b = req("POST", "/api/v1/pairing-codes")
    code = ok(s, b, "pairing code")["code"]
    s, b = req("POST", "/api/v1/pair", {"code": code, "name": "drill board"}, cookie=False)
    ok(s, b, "pair")
    open(sp("device_token"), "w").write(b["token"])
    s, b = req("POST", "/api/v1/mcp-tokens", {"name": "Claude Code"})
    ok(s, b, "mcp token")
    open(sp("mcp_token"), "w").write(b["token"])
    save("mcp_token_meta.json", {"id": b["id"], "name": b["name"]})
    board = Board()
    board.st["writer"] = hex32()
    board.save()
    print("setup: accounts owner+guest, board paired (device", b.get("id"), "), mcp token made")


def cmd_populate():
    board = Board()
    rnd = random.Random(7)
    today = time.time()
    # Board: a custom exercise, a trigger, a handle, a weight plate edit, its HA settings, its settings.
    custom = board.write("exercise", {"name": "Goblet squat", "short": "Gob", "primary": "quads", "secondary": ["glutes"],
                                      "equipment": "dumbbell", "dumbbells": 1, "weight_g": 16000, "sets": 3, "reps": 10,
                                      "rest_s": 90, "note": "board made", "how": None, "picture": None, "handle_id": None})
    board.write("trigger", {"label": "Workout music", "entity_id": "script.workout_music", "order": 0, "workout_music": True})
    board.write("trigger", {"label": "Fan", "entity_id": "script.fan", "order": 1, "workout_music": False})
    board.write("handle", {"name": "Short handle", "weight_g": 900, "count": 2, "is_default": False})
    ha = dict(SEED_REC[HA_SETTINGS_ID]["data"])
    ha.update({"media_player": {"entity_id": "media_player.living_room", "name": "Living room"},
               "ha_rest_alarm": "speaker", "reference_max_pct": 55})
    board.write("ha_settings", ha, rid=HA_SETTINGS_ID)
    st = dict(SEED_REC[SETTINGS_ID]["data"])
    st.update({"weekly_target": 3, "rest_alarm_stop_s": 30})
    board.write("settings", st, rid=SETTINGS_ID)
    # Five weeks of sessions, three a week, 8-14 sets each.
    n_sessions = n_sets = 0
    for days_back in range(35, 0, -1):
        if days_back % 7 not in (1, 3, 5):
            continue
        t0 = int((today - days_back * 86400) * 1000) - 3600_000
        day = time.strftime("%Y-%m-%d", time.gmtime(t0 / 1000))
        routine = ROUTINE_A if n_sessions % 2 == 0 else ROUTINE_B
        sess = board.write("session", {"routine_id": routine, "variant": 1, "started_at_ms": t0, "day": day}, at=t0)
        n_sessions += 1
        t = t0
        for k in range(rnd.randint(8, 14)):
            t += 150_000
            ex = EX[k % len(EX)]
            board.write("set", {"session_id": sess["id"], "exercise_id": ex, "set_no": k // len(EX) + 1,
                                "weight_g": 10000 + 2500 * rnd.randint(0, 20), "reps": rnd.randint(5, 12),
                                "logged_at_ms": t}, at=t)
            n_sets += 1
    c = board.sync()
    print(f"board: {n_sessions} sessions, {n_sets} sets + 7 other records; sync {c}")
    s, _ = req("PUT", "/api/v1/ha-options", {"media_players": [{"entity_id": "media_player.living_room", "name": "Living room"}],
                                             "notify_actions": ["notify.mobile_app_phone"]}, auth=board.token)
    ok(s, _, "ha-options")
    # Web: pictures, an exercise with a picture, a seed exercise given a picture, routine A edit, settings, rotation.
    p1, p2, p3 = upload_picture(1, 30000), upload_picture(2, 120000), upload_picture(3, 5000)
    newex = hex32()
    web_records([{"id": newex, "kind": "exercise", "hidden": False, "base_change_no": 0,
                  "data": {"name": "Hip thrust", "short": "Hip", "primary": "glutes", "secondary": ["hamstrings"],
                           "equipment": "barbell", "weight_g": 40000, "sets": 3, "reps": 10, "rest_s": 120,
                           "note": "web made", "how": "1. Back on bench.\n2. Drive hips up.", "picture": None,
                           "picture_upload": p1, "handle_id": None}}])
    web_edit(SEED["Bench press"], lambda d: d.update({"picture_upload": p2, "note": "pause at chest"}))
    web_edit(SEED["Deadlifts"], lambda d: d.update({"picture_upload": p3}))
    web_edit(ROUTINE_A, lambda d: d["items"].insert(0, {"exercise_id": newex, "sets": 3, "reps": 10, "rest_s": 120}))
    web_edit(SETTINGS_ID, lambda d: d.update({"remind_after_days": 4, "session_gap_min": 90}))
    web_edit(ROTATION_ID, lambda d: d.update({"routine_ids": [ROUTINE_B, ROUTINE_A]}))
    web_edit(HA_SETTINGS_ID, lambda d: d.update({"notify_action": "notify.mobile_app_phone"}))
    # Web: a session on today with 6 sets, and a correction (hide + new set with corrects).
    day = time.strftime("%Y-%m-%d", time.gmtime())
    ids = web_session(day, ROUTINE_B, [(EX[i % 4], 20000 + 1000 * i, 8) for i in range(6)])
    old = held(ids[2])
    web_edit(ids[2], hidden=True)
    corr = hex32()
    d = dict(old["data"])
    d.update({"weight_g": 25000, "reps": 9, "corrects": ids[2]})
    web_records([{"id": corr, "kind": "set", "hidden": False, "base_change_no": 0, "data": d}])
    # Web: hide one board set (an undo from the web).
    board_set = [r for r in board.st["own"] if r["kind"] == "set"][5]["id"]
    web_edit(board_set, hidden=True)
    # MCP: log three sets, save an exercise.
    for i in range(3):
        mcp_ok("log_set", {"request_id": f"pop-{i}", "exercise_id": SEED["Lateral raises"], "weight_g": 8000, "reps": 12 + i,
                           "day": day})
    mcp_ok("save_exercise", {"request_id": "pop-ex", "base_change_no": 0, "name": "Face pull", "primary": "shoulders",
                             "equipment": "machine"})
    save("populate.json", {"web_exercise": newex, "web_session": ids, "web_correction": corr, "web_hidden_board_set": board_set,
                           "pictures": [p1, p2, p3], "board_custom_exercise": custom["id"]})
    c = board.sync()
    print(f"web: 3 pictures, 1 new exercise, 2 seed exercises edited, routine/settings/rotation/ha edits, session of 6 sets, "
          f"1 correction, 1 board set hidden; mcp: 3 log_set + 1 save_exercise; board sync {c}")


def snapshot(name):
    recs, db_id = web_all()
    s, accounts = req("GET", "/api/v1/accounts")
    s, devices = req("GET", "/api/v1/devices")
    s, tokens = req("GET", "/api/v1/mcp-tokens")
    s, hao = req("GET", "/api/v1/ha-options")
    pics = {}
    for pid in sorted(load("pictures.json", {})):
        s, b = req("GET", f"/api/v1/pictures/{pid}", raw=True)
        pics[pid] = hashlib.sha256(b).hexdigest() if s == 200 else f"HTTP {s}"
    snap = {"db_id": db_id, "records": recs, "accounts": accounts, "devices": devices, "mcp_tokens": tokens,
            "ha_options": hao, "pictures": pics}
    save(f"snap-{name}.json", snap)
    by_kind = {}
    for r in recs.values():
        k = r["kind"] + (" (hidden)" if r["hidden"] else "")
        by_kind[k] = by_kind.get(k, 0) + 1
    print(f"snapshot {name}: db_id {db_id[:8]}…, {len(recs)} records {json.dumps(by_kind, sort_keys=True)}, "
          f"accounts {accounts}, devices {[(d['id'], d['revoked']) for d in devices['devices']]}, "
          f"mcp tokens {[(t['id'], t['name']) for t in tokens['tokens']]}, pictures {len(pics)}")
    return snap


def cmd_snapshot(name):
    snapshot(name)


def cmd_bookkeeping():
    """Only bookkeeping: logins, logouts, device requests, MCP reads, the same HA options again."""
    req("POST", "/api/v1/logout")
    jar.clear()
    ok(*req("POST", "/api/v1/login", {"username": "owner", "password": secret("owner_password")}), "login")
    b = Board()
    req("GET", "/api/v1/device", auth=b.token)
    b.sync()
    mcp_ok("list_exercises", {})
    s, _ = req("PUT", "/api/v1/ha-options", {"media_players": [{"entity_id": "media_player.living_room", "name": "Living room"}],
                                             "notify_actions": ["notify.mobile_app_phone"]}, auth=b.token)
    ok(s, _, "ha-options again")
    print("bookkeeping: logout+login, device check, board sync (nothing new), mcp read, same ha-options again")


def cmd_real_change():
    web_edit(SETTINGS_ID, lambda d: d.update({"heads_up_days": (d.get("heads_up_days") or 0) + 1}))
    print("real change: settings heads_up_days +1 (web)")


def cmd_change():
    """Many changes after the chosen backup, from the web, the board and MCP. Records what was made."""
    board = Board()
    pop = load("populate.json")
    made = {"board_sets": [], "board_sessions": [], "web_sets": [], "web_sessions": [], "mcp_sets": [], "pictures": [],
            "other": []}
    rnd = random.Random(99)
    day = time.strftime("%Y-%m-%d", time.gmtime())
    # Board: two new sessions today with 10 sets each, an undo (hide own set), an exercise edit, settings edit.
    for k in range(2):
        t0 = now_ms() - (2 - k) * 1800_000
        sess = board.write("session", {"routine_id": ROUTINE_A, "variant": 1, "started_at_ms": t0, "day": day}, at=t0)
        made["board_sessions"].append(sess["id"])
        for i in range(10):
            r = board.write("set", {"session_id": sess["id"], "exercise_id": EX[i % len(EX)], "set_no": i // len(EX) + 1,
                                    "weight_g": 30000 + 500 * rnd.randint(0, 10), "reps": rnd.randint(6, 10),
                                    "logged_at_ms": t0 + i * 60_000}, at=t0 + i * 60_000)
            made["board_sets"].append(r["id"])
    last = [r for r in board.st["own"] if r["id"] == made["board_sets"][-1]][0]
    board.write("set", last["data"], rid=last["id"], hidden=True)  # undo the last set on the board
    made["board_undo"] = last["id"]
    cust = [r for r in board.st["own"] if r["id"] == pop["board_custom_exercise"]][-1]
    d = dict(cust["data"]); d.update({"weight_g": 20000, "note": "board edit after backup"})
    board.write("exercise", d, rid=cust["id"])
    st = board.view()[SETTINGS_ID]
    d = dict(st["data"]); d.update({"weekly_target": 4})
    board.write("settings", d, rid=SETTINGS_ID)
    c = board.sync()
    print(f"board after backup: 2 sessions, 20 sets, 1 undo, exercise edit, settings edit; sync {c}")
    # Web: new pictures, edited exercise, a session with 5 sets, a correction, an undo of a board set, settings.
    p4, p5 = upload_picture(4, 60000), upload_picture(5, 200000)
    made["pictures"] = [p4, p5]
    web_edit(pop["web_exercise"], lambda d: d.update({"picture_upload": p4, "name": "Hip thrust (edited)", "weight_g": 50000}))
    web_edit(SEED["Front squats"], lambda d: d.update({"picture_upload": p5}))
    web_edit(SETTINGS_ID, lambda d: d.update({"remind_after_days": 6, "rest_alarm_stop_s": 5}))
    web_edit(HA_SETTINGS_ID, lambda d: d.update({"reference_max_pct": 80}))
    ids = web_session(day, ROUTINE_A, [(EX[i], 15000 + 500 * i, 10) for i in range(5)])
    made["web_sessions"].append(ids[0]); made["web_sets"] += ids[1:]
    old = held(ids[1]); web_edit(ids[1], hidden=True)
    corr = hex32(); d = dict(old["data"]); d.update({"weight_g": 16000, "corrects": ids[1]})
    web_records([{"id": corr, "kind": "set", "hidden": False, "base_change_no": 0, "data": d}])
    made["web_sets"].append(corr)
    made["web_hidden_board_set_after"] = made["board_sets"][3]
    web_edit(made["board_sets"][3], hidden=True)
    newex = hex32()
    web_records([{"id": newex, "kind": "exercise", "hidden": False, "base_change_no": 0,
                  "data": {"name": "Cable row", "primary": "back", "secondary": [], "equipment": "machine", "weight_g": 30000,
                           "sets": 3, "reps": 12, "rest_s": 90, "note": "", "how": None, "picture": None,
                           "picture_upload": p4, "handle_id": None}}])
    made["other"].append(newex)
    # MCP: four sets, a correction, an exercise edit, hide a session.
    for i in range(4):
        r = mcp_ok("log_set", {"request_id": f"chg-{i}", "exercise_id": SEED["Biceps curls"], "weight_g": 12000, "reps": 10 + i,
                               "day": day})
        made["mcp_sets"].append(r["set_id"])
    rs = held(made["mcp_sets"][0])
    r = mcp_ok("correct_set", {"request_id": "chg-corr", "set_id": rs["id"], "base_change_no": rs["change_no"], "weight_g": 13000,
                               "reps": 10})
    made["mcp_sets"].append(r["set_id"])
    ex = held(SEED["Skull crushers"])
    mcp_ok("save_exercise", {"id": ex["id"], "base_change_no": ex["change_no"], "note": "mcp edit after backup"})
    # Account side: a new MCP token, the old one stays; a new account; revoke nothing yet.
    s, b = req("POST", "/api/v1/mcp-tokens", {"name": "after backup"}); ok(s, b, "mcp token 2")
    open(sp("mcp_token2"), "w").write(b["token"])
    made["mcp_token2_id"] = b["id"]
    late_old = secrets.token_urlsafe(12)
    open(sp("late_old_password"), "w").write(late_old)
    ok(*req("POST", "/api/v1/accounts", {"username": "late", "password": late_old}), "account late")
    # `late` changes its own password through its own login (its own cookie, not the owner's).
    late_new = secrets.token_urlsafe(12)
    s, _ = own_login_call("late", late_old, "POST", "/api/v1/password",
                          {"current_password": late_old, "new_password": late_new})
    ok(s, _, "late changes its password")
    open(sp("late_password"), "w").write(late_new)
    # The owner's cookie before the restore: a restore ends every web login.
    open(sp("old_cookie"), "w").write(json.dumps([(c.name, c.value) for c in jar]))
    # Revoke the first MCP token after the backup (does a restore bring it back?).
    meta = load("mcp_token_meta.json")
    ok(*req("DELETE", f"/api/v1/mcp-tokens/{meta['id']}"), "revoke mcp token 1")
    made["revoked_mcp_token"] = meta["id"]
    # Change the guest's password? Needs its session; instead remove the guest account after the backup.
    ok(*req("DELETE", "/api/v1/accounts/guest"), "remove guest")
    c = board.sync()
    save("changes.json", made)
    print(f"web after backup: 2 pictures, 2 exercise edits, 1 new exercise, settings+ha edits, session of 5 sets + 1 correction, "
          f"1 board set hidden; mcp: 4 log_set, 1 correct_set, 1 save_exercise; mcp token 2 made, token 1 revoked; account "
          f"'late' added, 'guest' removed; board sync {c}")


def cmd_board_sync():
    c = Board().sync()
    print(f"board sync: {c}")


def cmd_relogin():
    jar.clear()
    s, b = req("GET", "/api/v1/me")
    print("me without cookie:", s)
    s, b = req("POST", "/api/v1/login", {"username": "owner", "password": secret("owner_password")})
    print("owner login:", s)


def cmd_verify(before, after_name):
    """Compare the snapshot `before` (taken when the backup was made) with the state now, and with what was changed."""
    a = load(f"snap-{before}.json")
    b = snapshot(after_name)
    made = load("changes.json", {})
    ra, rb = a["records"], b["records"]
    missing = [i for i in ra if i not in rb]
    differ = []
    for i, r in ra.items():
        if i in rb:
            x, y = r, rb[i]
            if (x["kind"], x["hidden"], x["data"], x["writer"], x["changed_at_ms"]) != (y["kind"], y["hidden"], y["data"], y["writer"], y["changed_at_ms"]):
                differ.append(i)
    extra = [i for i in rb if i not in ra]
    print(f"db_id before {a['db_id'][:8]}…, now {b['db_id'][:8]}…, changed: {a['db_id'] != b['db_id']}")
    print(f"records in backup-time snapshot missing now: {len(missing)}; differing: {len(differ)}; new: {len(extra)}")
    for i in differ[:20]:
        print("  differs:", ra[i]["kind"], i, "hidden", ra[i]["hidden"], "->", rb[i]["hidden"], "writer",
              ra[i]["writer"][:6], "->", rb[i]["writer"][:6])
    pa, pb = a["pictures"], b["pictures"]
    want = load("pictures.json", {})
    print("pictures byte-for-byte (sha256 equal to upload):",
          {p: (pb.get(p) == want[p]) for p in sorted(want)})
    if made:
        def present(i, visible=None):
            r = rb.get(i)
            if r is None:
                return "lost"
            return "hidden" if r["hidden"] else "shown"
        for k in ["board_sessions", "board_sets", "web_sessions", "web_sets", "mcp_sets", "pictures", "other"]:
            if k == "pictures":
                st = {p: ("ok" if pb.get(p) == want.get(p) else "lost") for p in made[k]}
            else:
                st = {}
                for i in made[k]:
                    v = present(i)
                    st[v] = st.get(v, 0) + 1
            print(f"  made after backup, {k}: {st}")
        for k in ["board_undo", "web_hidden_board_set_after"]:
            if k in made:
                print(f"  {k}: {present(made[k])}")
    return a, b


def own_login_call(user, password, method, path, body=None):
    """Logs `user` in with a cookie jar of its own and makes one call with it: (status, body); (login status, None) when the
    login fails."""
    j = http.cookiejar.CookieJar()
    op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(j))

    def call(m, pth, b):
        r = urllib.request.Request(BASE + pth, data=json.dumps(b).encode() if b is not None else None, method=m)
        if b is not None:
            r.add_header("content-type", "application/json")
        try:
            with op.open(r, timeout=30) as resp:
                out = resp.read()
                return resp.status, json.loads(out) if out else None
        except urllib.error.HTTPError as e:
            return e.code, None

    s, _ = call("POST", "/api/v1/login", {"username": user, "password": password})
    if s != 200:
        return s, None
    return call(method, path, body)


def cmd_restore(copy, *flags):
    """server/tools/restore.sh in plain-binary mode on the drill's data folder (the server must be stopped)."""
    cmd = [os.path.join(REPO, "server", "tools", "restore.sh"), "--binary", os.environ["DRILL_BIN"], "--data",
           os.environ["DRILL_DATA"], copy, "--yes", *flags]
    r = subprocess.run(cmd, capture_output=True, text=True)
    print(r.stdout.rstrip())
    if r.stderr.strip():
        print(r.stderr.rstrip())
    print(f"restore.sh exit {r.returncode}")
    sys.exit(r.returncode)


def cmd_verify_full(before):
    """Exit 1 on any difference between the snapshot `before` and now (bookkeeping and the db_id left out)."""
    a = load(f"snap-{before}.json")
    b = snapshot(before + "-after")
    bad = []
    ra, rb = a["records"], b["records"]
    for i in sorted(set(ra) | set(rb)):
        x, y = ra.get(i), rb.get(i)
        key = lambda r: None if r is None else (r["kind"], r["hidden"], r["data"], r["writer"], r["changed_at_ms"])
        if key(x) != key(y):
            bad.append(f"record {i} ({(x or y)['kind']}): {'missing' if y is None else 'new' if x is None else 'differs'}")
    if a["pictures"] != b["pictures"]:
        bad.append(f"pictures differ: {a['pictures']} -> {b['pictures']}")
    if a["accounts"] != b["accounts"]:
        bad.append(f"accounts: {a['accounts']} -> {b['accounts']}")
    strip = lambda ds: [{k: v for k, v in d.items() if k != "last_seen_ms"} for d in ds["devices"]]
    if strip(a["devices"]) != strip(b["devices"]):
        bad.append(f"devices: {strip(a['devices'])} -> {strip(b['devices'])}")
    toks = lambda t: [(x["id"], x["name"]) for x in t["tokens"]]
    if toks(a["mcp_tokens"]) != toks(b["mcp_tokens"]):
        bad.append(f"mcp tokens: {toks(a['mcp_tokens'])} -> {toks(b['mcp_tokens'])}")
    hao = lambda h: {k: v for k, v in (h or {}).items() if k not in ("updated_at_ms", "received_at_ms")}
    if hao(a["ha_options"]) != hao(b["ha_options"]):
        bad.append("ha options differ")
    for line in bad[:30]:
        print("  DIFF", line)
    print(f"verify-full {before}: {len(ra)} records then, {len(rb)} now; {len(bad)} difference(s)")
    sys.exit(1 if bad else 0)


def cmd_security_check():
    """Exit 1 unless the security state after the restore is the one before it."""
    bad = []
    ping = {"jsonrpc": "2.0", "id": 1, "method": "ping"}
    hdr = {"mcp-protocol-version": "2025-11-25"}
    s1, _ = req("POST", "/mcp", ping, auth=secret("mcp_token"), headers=hdr)
    s2, _ = req("POST", "/mcp", ping, auth=secret("mcp_token2"), headers=hdr)
    if s1 != 401:
        bad.append(f"revoked MCP token: {s1}, want 401")
    if s2 != 200:
        bad.append(f"new MCP token: {s2}, want 200")
    s, _ = own_login_call("guest", secret("guest_password"), "GET", "/api/v1/me")
    if s != 401:
        bad.append(f"removed guest logs in: {s}, want 401")
    s, _ = own_login_call("late", secret("late_password"), "GET", "/api/v1/me")
    if s != 200:
        bad.append(f"late with its new password: {s}, want 200")
    s, _ = own_login_call("late", secret("late_old_password"), "GET", "/api/v1/me")
    if s != 401:
        bad.append(f"late with its old password: {s}, want 401")
    j = http.cookiejar.CookieJar()
    for name, value in json.loads(open(sp("old_cookie")).read()):
        j.set_cookie(http.cookiejar.Cookie(0, name, value, None, False, BASE.split("//")[1].split(":")[0], False, False,
                                           "/", True, False, None, False, None, None, {}))
    op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(j))
    try:
        with op.open(BASE + "/api/v1/me", timeout=30) as resp:
            s = resp.status
    except urllib.error.HTTPError as e:
        s = e.code
    if s != 401:
        bad.append(f"the cookie from before the restore: {s}, want 401")
    for line in bad:
        print("  FAIL", line)
    print(f"security-check: {6 - len(bad)}/6 as before the restore")
    sys.exit(1 if bad else 0)


def cmd_crash_loop():
    """Web sessions with one set each, one batch per request, until a request fails (the server was killed). Every
    batch answered 200 is recorded in crash.json as it is answered."""
    day = time.strftime("%Y-%m-%d", time.gmtime())
    done = []
    while True:
        sid, setid = hex32(), hex32()
        t = now_ms()
        recs = [{"id": sid, "kind": "session", "hidden": False, "base_change_no": 0,
                 "data": {"routine_id": ROUTINE_A, "variant": 1, "started_at_ms": t, "day": day}},
                {"id": setid, "kind": "set", "hidden": False, "base_change_no": 0,
                 "data": {"session_id": sid, "exercise_id": EX[0], "set_no": 1, "weight_g": 20000, "reps": 5,
                          "logged_at_ms": t}}]
        save("crash_pending.json", [sid, setid])
        try:
            s, _ = req("POST", "/api/v1/records", {"records": recs})
        except Exception:
            break
        if s != 200:
            break
        done.append([sid, setid])
        save("crash.json", done)
    print(f"crash-loop: {len(done)} batches answered 200 before the server went away")


def cmd_crash_check():
    """Exit 1 unless every batch answered 200 is there, and no set is there without its session."""
    done = load("crash.json", [])
    recs, _ = web_all()
    lost = [p for p in done if p[0] not in recs or p[1] not in recs]
    sessions = {i for i, r in recs.items() if r["kind"] == "session"}
    orphans = [i for i, r in recs.items() if r["kind"] == "set" and r["data"].get("session_id") not in sessions]
    pending = load("crash_pending.json", [])
    half = False
    if pending and pending not in done:
        there = [i in recs for i in pending]
        half = any(there) and not all(there)
        print(f"crash-check: the batch without a reply: {'whole' if all(there) else 'half' if half else 'absent'}")
    print(f"crash-check: {len(done)} answered batches, {len(lost)} missing; sets without their session: {len(orphans)}")
    sys.exit(1 if lost or orphans or half else 0)


def cmd_board_view_diff(*flags):
    """Board's view vs the server's: records the board shows that the server lacks, and hidden-state differences."""
    board = Board()
    bv = board.view()
    sv, _ = web_all()
    only_board = [i for i in bv if i not in sv and bv[i]["writer"] != "0" * 32]
    hidden_diff = [i for i in bv if i in sv and bv[i]["hidden"] != sv[i]["hidden"]]
    data_diff = [i for i in bv if i in sv and bv[i]["data"] != sv[i]["data"]]
    kinds = {}
    for i in only_board:
        kinds[bv[i]["kind"]] = kinds.get(bv[i]["kind"], 0) + 1
    print(f"board view: {len(bv)} records; only on the board: {len(only_board)} {kinds}; hidden differs: {len(hidden_diff)}; "
          f"data differs: {len(data_diff)}")
    for i in hidden_diff + data_diff:
        print("  ", bv[i]["kind"], i, "board hidden", bv[i]["hidden"], "server hidden", sv[i]["hidden"],
              "board writer", bv[i]["writer"][:6], "server writer", sv[i]["writer"][:6])
    save("board_view_diff.json", {"only_board": only_board, "hidden_diff": hidden_diff, "data_diff": data_diff})
    if "--expect-none" in flags and (only_board or hidden_diff or data_diff):
        sys.exit(1)


def cmd_mcp_check():
    for name in ["mcp_token", "mcp_token2"]:
        if not os.path.exists(sp(name)):
            continue
        body = {"jsonrpc": "2.0", "id": 1, "method": "ping"}
        s, b = req("POST", "/mcp", body, auth=secret(name), headers={"mcp-protocol-version": "2025-11-25"})
        print(f"{name}: ping -> HTTP {s}")


def cmd_device_check():
    s, b = req("GET", "/api/v1/device", auth=Board().token)
    print("board token: GET /device ->", s, b if s != 200 else "")


def cmd_web_pending():
    p = load("web_pending.json")
    s, b = req("POST", "/api/v1/records", {"records": [p]})
    print("web outbox resend of the pending set:", s, b.get("error") if isinstance(b, dict) and "error" in b else "stored")
    recs, _ = web_all()
    print("its session on the server:", p["data"]["session_id"] in recs, "; the set on the server:", p["id"] in recs)


if __name__ == "__main__":
    cmd = sys.argv[2]
    args = sys.argv[3:]
    globals()["cmd_" + cmd.replace("-", "_")](*args)
