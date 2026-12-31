#!/usr/bin/env python3
"""Compares a restored database with what it must hold: the backup copy plus every change log entry after the copy's
place, applied here independently of the server (records by the protocol's conflict rule, then pictures, accounts,
devices, MCP tokens and the HA options as their owners replay them).

Usage: compare.py <restored.db> <backup copy.db> <changes dir>
Prints counts and hashes only, never a record's content, a hash of a password or token, or any id that is a secret.
Exit 0 when nothing is missing, extra or changed; 1 otherwise. Opens every file read-only.
"""
import base64
import glob
import hashlib
import json
import os
import sqlite3
import sys

restored_path, backup_path, changes = sys.argv[1:4]


def ro(path):
    return sqlite3.connect(f"file:{path}?mode=ro", uri=True)


def canon(v):
    return json.dumps(v, sort_keys=True, separators=(",", ":"), ensure_ascii=False)


def sha(text):
    return hashlib.sha256(text.encode() if isinstance(text, str) else text).hexdigest()


def records(c):
    out = {}
    for rid, kind, hidden, data, writer, at, approx, cno in c.execute(
            "SELECT id, kind, hidden, data, writer, changed_at_ms, approx, change_no FROM records"):
        out[rid] = {"kind": kind, "hidden": bool(hidden), "data": canon(json.loads(data)), "writer": writer,
                    "changed_at_ms": at, "approx": bool(approx), "change_no": cno}
    return out


def key(r):
    return (r["kind"], r["hidden"], r["data"], r["writer"], r["changed_at_ms"], r["approx"])


def wins(new, old):
    """server/src/slices/records/conflict.rs `wins`."""
    if new["changed_at_ms"] != old["changed_at_ms"]:
        return new["changed_at_ms"] > old["changed_at_ms"]
    if new["approx"] != old["approx"]:
        return not new["approx"]
    return new["writer"] > old["writer"]


backup = ro(backup_path)
restored = ro(restored_path)
log_id, place = backup.execute("SELECT log_id, n FROM change_log_state WHERE id = 1").fetchone()

# The log the copy names, whole lines only, voided entries left out.
entries = []
for f in sorted(glob.glob(os.path.join(changes, log_id, "*.jsonl"))):
    data = open(f, "rb").read()
    whole = data[: data.rfind(b"\n") + 1]
    for line in whole.splitlines():
        if line.strip():
            entries.append(json.loads(line))
entries.sort(key=lambda e: e["n"])
voided = [(e["body"]["from"], e["body"]["to"]) for e in entries if e["owner"] == "log" and e["kind"] == "void"]
after = [e for e in entries if e["n"] > place and not (e["owner"] == "log" and e["kind"] == "void")
         and not any(a <= e["n"] <= b for a, b in voided)]
by_owner = {}
for e in after:
    by_owner[f'{e["owner"]}/{e["kind"]}'] = by_owner.get(f'{e["owner"]}/{e["kind"]}', 0) + 1

# Records.
want = records(backup)
versions = 0
for e in after:
    if e["owner"] != "records":
        continue
    for v in e["body"]["records"]:
        versions += 1
        new = {"kind": v["kind"], "hidden": bool(v["hidden"]), "data": canon(v["data"]), "writer": v["writer"],
               "changed_at_ms": v["changed_at_ms"], "approx": bool(v.get("approx", False))}
        old = want.get(v["id"])
        if old is None or wins(new, old):
            want[v["id"]] = new
got = records(restored)
missing = [i for i in want if i not in got]
extra = [i for i in got if i not in want]
changed = [i for i in want if i in got and key(want[i]) != key(got[i])]


def agg(rs):
    return sha("".join(f"{i}:{sha(canon(list(key(rs[i]))))}\n" for i in sorted(rs)))[:16]


def kinds(rs):
    out = {}
    for r in rs.values():
        k = r["kind"] + (" (hidden)" if r["hidden"] else "")
        out[k] = out.get(k, 0) + 1
    return dict(sorted(out.items()))


# Pictures: id -> sha256 of the bytes.
want_pics = {i: sha(b) for i, b in backup.execute("SELECT id, bytes FROM pictures")}
for e in after:
    if e["owner"] == "pictures" and e["kind"] == "added":
        want_pics.setdefault(e["body"]["id"], sha(base64.b64decode(e["body"]["bytes"])))
got_pics = {i: sha(b) for i, b in restored.execute("SELECT id, bytes FROM pictures")}

# Accounts, devices, MCP tokens: compared by id with their secrets hashed again, never printed.
acc = {i: (u, sha(h)) for i, u, h in backup.execute("SELECT id, username, password_hash FROM accounts")}
dev = {i: (n, sha(h), r is not None) for i, n, h, r in backup.execute(
    "SELECT id, name, token_hash, revoked_at_ms FROM devices")}
tok = {i: (n, a, sha(h), r is not None) for i, n, a, h, r in backup.execute(
    "SELECT id, name, account_id, token_hash, revoked_at_ms FROM mcp_tokens")}
ha = backup.execute("SELECT body FROM ha_options").fetchone()
ha = sha(ha[0]) if ha else None
for e in after:
    b, k = e["body"], e["kind"]
    if e["owner"] == "accounts":
        if k == "created":
            acc[b["id"]] = (b["username"], sha(b["password_hash"]))
        elif k == "password":
            acc[b["id"]] = (acc[b["id"]][0], sha(b["password_hash"]))
        elif k == "removed":
            acc.pop(b["id"], None)
            tok = {i: t for i, t in tok.items() if t[1] != b["id"]}
    elif e["owner"] == "devices":
        if k == "paired":
            dev[b["id"]] = (b["name"], sha(b["token_hash"]), False)
        elif k == "revoked" and b["id"] in dev:
            dev[b["id"]] = dev[b["id"]][:2] + (True,)
    elif e["owner"] == "mcp_access":
        if k == "created":
            tok[b["id"]] = (b["name"], b["account_id"], sha(b["token_hash"]), False)
        elif k == "revoked" and b["id"] in tok:
            tok[b["id"]] = tok[b["id"]][:3] + (True,)
    elif e["owner"] == "home_assistant" and k == "options":
        ha = sha(b["body"])
got_acc = {i: (u, sha(h)) for i, u, h in restored.execute("SELECT id, username, password_hash FROM accounts")}
got_dev = {i: (n, sha(h), r is not None) for i, n, h, r in restored.execute(
    "SELECT id, name, token_hash, revoked_at_ms FROM devices")}
got_tok = {i: (n, a, sha(h), r is not None) for i, n, a, h, r in restored.execute(
    "SELECT id, name, account_id, token_hash, revoked_at_ms FROM mcp_tokens")}
got_ha = restored.execute("SELECT body FROM ha_options").fetchone()
got_ha = sha(got_ha[0]) if got_ha else None


def same(a, b):
    return sum(1 for i in a if a.get(i) != b.get(i)) + sum(1 for i in b if i not in a)


checks = [
    ("records: missing / extra / changed", f"{len(missing)} / {len(extra)} / {len(changed)}",
     not (missing or extra or changed)),
    ("records: aggregate content hash (expected = restored)", f"{agg(want)} = {agg(got)}", agg(want) == agg(got)),
    ("pictures: bytes differ or missing", str(same(want_pics, got_pics)), same(want_pics, got_pics) == 0),
    ("accounts differ (id, name, hash of the hash)", str(same(acc, got_acc)), same(acc, got_acc) == 0),
    ("devices differ (id, name, hash of the hash, revoked)", str(same(dev, got_dev)), same(dev, got_dev) == 0),
    ("MCP tokens differ (id, name, account, hash of the hash, revoked)", str(same(tok, got_tok)),
     same(tok, got_tok) == 0),
    ("HA options body", "equal" if ha == got_ha else "differs", ha == got_ha),
]
print(f"copy's place: log {log_id[:8]}…, entry {place}; log entries read: {len(entries)}, "
      f"after the place (not voided): {len(after)}, voided ranges: {len(voided)}")
print(f"entries after the place by owner/kind: {json.dumps(by_owner, sort_keys=True)}")
print(f"record versions after the place: {versions}")
print(f"backup: {len(records(backup))} records {json.dumps(kinds(records(backup)))}; "
      f"max change_no {max([r['change_no'] for r in records(backup).values()] or [0])}")
print(f"restored: {len(got)} records {json.dumps(kinds(got))}; "
      f"max change_no {max([r['change_no'] for r in got.values()] or [0])}")
print(f"pictures {len(got_pics)}, accounts {len(got_acc)}, devices {len(got_dev)} "
      f"({sum(1 for d in got_dev.values() if not d[2])} live), MCP tokens {len(got_tok)} "
      f"({sum(1 for t in got_tok.values() if not t[3])} live)")
ok = True
for name, value, passed in checks:
    print(f"{'PASS' if passed else 'FAIL'}  {name}: {value}")
    ok = ok and passed
sys.exit(0 if ok else 1)
