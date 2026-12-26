import { snapshotOf } from "../../test/snapshot";
import { countedSessions, isSessionCounted, isSetCounted } from "./counted";
import type { LoggedSet, Session } from "./records";

const exercise = snapshotOf().exercises[0]!;
const base = {
  hidden: false,
  changeNo: 1,
  changedAtMs: 1000,
  extra: {},
  raw: {},
};

function session(id: string, over: Partial<Session> = {}): Session {
  return {
    ...base,
    id,
    routineId: null,
    variant: null,
    startedAtMs: 1000,
    day: "2026-12-21",
    rest: null,
    ...over,
  };
}

function set(
  id: string,
  sessionId: string,
  over: Partial<LoggedSet> = {},
): LoggedSet {
  return {
    ...base,
    id,
    sessionId,
    exerciseId: exercise.id,
    setNo: 1,
    weightG: 60000,
    reps: 8,
    loggedAtMs: 1000,
    corrects: null,
    ...over,
  };
}

test("a visible session and its visible set count", () => {
  const s = snapshotOf({ sessions: [session("a")], sets: [set("1", "a")] });
  expect(isSessionCounted(s, s.sessions[0]!)).toBe(true);
  expect(isSetCounted(s, s.sets[0]!)).toBe(true);
});

test("a hidden session counts again when a set changed after it", () => {
  const hidden = session("a", { hidden: true, changedAtMs: 2000 });
  const older = set("1", "a", { changedAtMs: 2000 });
  const before = snapshotOf({ sessions: [hidden], sets: [older] });
  expect(isSessionCounted(before, hidden)).toBe(false);
  expect(isSetCounted(before, older)).toBe(false);

  const later = set("2", "a", { changedAtMs: 2001 });
  const after = snapshotOf({ sessions: [hidden], sets: [older, later] });
  expect(isSessionCounted(after, hidden)).toBe(true);
  expect(isSetCounted(after, older)).toBe(true);
  expect(countedSessions(after)).toEqual([hidden]);
});

test("only a set that could count brings a session back", () => {
  const hidden = session("a", { hidden: true, changedAtMs: 2000 });
  for (const over of [{ hidden: true }, { exerciseId: "gone" }]) {
    const s = snapshotOf({
      sessions: [hidden],
      sets: [set("1", "a", { changedAtMs: 3000, ...over })],
    });
    expect(isSessionCounted(s, hidden)).toBe(false);
  }
});

test("a set of a missing exercise does not count", () => {
  const s = snapshotOf({
    sessions: [session("a")],
    sets: [set("1", "a", { exerciseId: "gone" })],
  });
  expect(isSetCounted(s, s.sets[0]!)).toBe(false);
  expect(countedSessions(s)).toHaveLength(1);
});

test("a hidden exercise still has a record", () => {
  const s = snapshotOf({
    exercises: [{ ...exercise, hidden: true }],
    sessions: [session("a")],
    sets: [set("1", "a")],
  });
  expect(isSetCounted(s, s.sets[0]!)).toBe(true);
});

test("a hidden set, a set without its session and a session without a day do not count", () => {
  const s = snapshotOf({
    sessions: [session("a"), session("b", { day: null })],
    sets: [set("1", "a", { hidden: true }), set("2", "gone"), set("3", "b")],
  });
  for (const each of s.sets) expect(isSetCounted(s, each)).toBe(false);
  expect(isSessionCounted(s, s.sessions[1]!)).toBe(false);
  expect(countedSessions(s).map((c) => c.id)).toEqual(["a"]);
});

test("counted sessions come by id", () => {
  const s = snapshotOf({ sessions: [session("b"), session("a")] });
  expect(countedSessions(s).map((c) => c.id)).toEqual(["a", "b"]);
});

test("a set of an exercise without a stored name does not count, as on the device and the server", () => {
  const hidden = session("b", { hidden: true, changedAtMs: 2000 });
  for (const raw of [{}, { name: 7 }, { name: null }]) {
    const s = snapshotOf({
      exercises: [{ ...exercise, name: "", raw }],
      sessions: [session("a"), hidden],
      sets: [set("1", "a"), set("2", "b", { changedAtMs: 3000 })],
    });
    for (const each of s.sets) expect(isSetCounted(s, each)).toBe(false);
    // Nor does it bring a deleted session back.
    expect(isSessionCounted(s, hidden)).toBe(false);
  }
  // An empty name is still a name.
  const s = snapshotOf({
    exercises: [{ ...exercise, raw: { ...exercise.raw, name: "" } }],
    sessions: [session("a")],
    sets: [set("1", "a")],
  });
  expect(isSetCounted(s, s.sets[0]!)).toBe(true);
});

// The device's `decode_exercise` refuses these, and its sets then count nowhere.
test.each([
  ["name", undefined],
  ["name", 7],
  ["primary", undefined],
  ["primary", "neck"],
  ["secondary", null],
  ["secondary", "triceps"],
  ["secondary", ["triceps", "neck"]],
  ["secondary", [1]],
  ["equipment", undefined],
  ["equipment", "cable"],
])(
  "a set of an exercise the device refuses does not count (%s: %s)",
  (key, value) => {
    const raw = { ...exercise.raw, [key]: value };
    if (value === undefined) delete raw[key];
    const s = snapshotOf({
      exercises: [{ ...exercise, raw }],
      sessions: [session("a")],
      sets: [set("1", "a")],
    });
    expect(isSetCounted(s, s.sets[0]!)).toBe(false);
  },
);

test("an exercise without secondary groups still counts", () => {
  const raw = { ...exercise.raw };
  delete raw.secondary;
  const s = snapshotOf({
    exercises: [{ ...exercise, raw }],
    sessions: [session("a")],
    sets: [set("1", "a")],
  });
  expect(isSetCounted(s, s.sets[0]!)).toBe(true);
});
