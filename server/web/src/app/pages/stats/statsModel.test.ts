import { seedRecords, snapshotOf } from "../../../../test/snapshot";
import type {
  ExerciseSeriesReply,
  MuscleGroupsReply,
  PulledRecord,
  TrainingDaysReply,
} from "../../../api/types";
import { buildSnapshot } from "../../../model/replica";
import {
  consistency,
  exerciseCard,
  exerciseOrder,
  muscleRows,
  pointDetail,
  rangeLabel,
  rangeWeeks,
  sessionLog,
} from "./statsModel";

type Point = ExerciseSeriesReply["points"][number];

const point = (day: string, weight_g: number, reps: number): Point => ({
  day,
  weight_g,
  reps,
  volume_g: weight_g * reps,
  best: false,
  session_id: null,
});

const series = (
  points: Point[],
  sessions = points.length,
): ExerciseSeriesReply => ({
  exercise_id: "e",
  name: "Deadlifts",
  range: "12w",
  sessions,
  bucket: "session",
  points,
});

const named = (name: string) => seedRecords.find((r) => r.data.name === name)!;

test("range label matches the mockup", () => {
  expect(rangeLabel("12w", "2026-12-23", "2026-09-28")).toBe(
    "28 Sep to 23 Dec 2026",
  );
});

test("a range across years names both", () => {
  expect(rangeLabel("1y", "2026-12-23", "2025-12-29")).toBe(
    "29 Dec 2025 to 23 Dec 2026",
  );
});

test("exercise card numbers", () => {
  const card = exerciseCard(
    series(
      [point("2026-09-28", 52_500, 8), point("2026-12-21", 60_000, 8)],
      11,
    ),
    "barbell",
  );
  expect(card).toEqual({
    big: "60",
    unit: "KG",
    reps: "8",
    change: "+7.5",
    changeUnit: "KG",
    count: "11",
  });
});

test("a dumbbell card reads KG EACH", () => {
  const two = series([
    point("2026-09-28", 14_000, 10),
    point("2026-12-21", 14_000, 12),
  ]);
  expect(exerciseCard(two, "dumbbell")).toMatchObject({
    big: "14",
    unit: "KG EACH",
    change: "+0",
    changeUnit: "KG",
  });
});

test("one point has no change", () => {
  const card = exerciseCard(
    series([point("2026-12-21", 14_000, 12)]),
    "dumbbell",
  );
  expect(card).toMatchObject({ change: "–", changeUnit: "" });
});

test("a lighter latest set shows a minus change", () => {
  const card = exerciseCard(
    series([point("2026-09-28", 60_000, 8), point("2026-12-21", 57_500, 8)]),
    "barbell",
  );
  expect(card!.change).toBe("−2.5");
});

test("a bodyweight exercise without added weight counts reps", () => {
  const card = exerciseCard(
    series([point("2026-09-28", 0, 15), point("2026-12-21", 0, 20)]),
    "bodyweight",
  );
  expect(card).toMatchObject({
    big: "20",
    unit: "REPS",
    reps: "",
    change: "+5",
    changeUnit: "REPS",
  });
});

test("no points, no card", () => {
  expect(exerciseCard(series([]), "barbell")).toBeNull();
});

test("cards come in routine order, a shared exercise at its first place", () => {
  const snapshot = buildSnapshot(seedRecords);
  const listed = ["Deadlifts", "Standing calf raises", "Front squats"].map(
    (name) => ({ exercise_id: named(name).id }),
  );
  expect(
    exerciseOrder(snapshot, listed).map((entry) => entry.exercise_id),
  ).toEqual(
    ["Front squats", "Standing calf raises", "Deadlifts"].map(
      (name) => named(name).id,
    ),
  );
});

test("a session without a routine is a free session, an unknown one says nothing", () => {
  const session = {
    id: "s",
    hidden: false,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    routineId: null,
    variant: null,
    startedAtMs: null,
    day: "2026-12-21",
    rest: null,
  };
  const snapshot = snapshotOf({ sessions: [session] });
  expect(pointDetail(snapshot, "s")).toBe("Free session");
  expect(pointDetail(snapshot, "other")).toBeUndefined();
  expect(pointDetail(snapshot, null)).toBeUndefined();
});

const sets = (main: number, helping = 0, volume_g = 0) => ({
  main,
  helping,
  volume_g,
});

const muscles = (
  ...weeks: [string, MuscleGroupsReply["weeks"][number]["groups"]][]
): MuscleGroupsReply => ({
  range: "4w",
  weeks: weeks.map(([start, groups]) => ({ start, groups })),
});

// Today is Wed 23 Dec, in W52.
const threeWeeks = muscles(
  ["2026-12-07", { chest: sets(3, 0, 100_000) }],
  ["2026-12-14", { chest: sets(6, 2, 400_000), back: sets(4, 0, 250_400) }],
  ["2026-12-21", { chest: sets(9, 9, 900_000) }],
);

test("muscle rows use complete weeks", () => {
  const { rows, total } = muscleRows(threeWeeks, "sets", "2026-12-23", "all");
  expect(rows.map((row) => row.group).slice(0, 3)).toEqual([
    "chest",
    "back",
    "shoulders",
  ]);
  expect(rows).toHaveLength(12);
  expect(rows[0]).toEqual({
    group: "chest",
    bars: [
      { key: "2026-12-07", label: "W50", main: 3, helping: 0, current: false },
      { key: "2026-12-14", label: "W51", main: 6, helping: 2, current: true },
    ],
    last: "6",
    avg: "4.5",
  });
  expect(rows[1]).toMatchObject({ last: "4", avg: "2.0" });
  expect(total).toMatchObject({ group: null, last: "10", avg: "6.5" });
  expect(total.bars.map((bar) => bar.main)).toEqual([3, 10]);
});

test("volume rows read kg", () => {
  const { rows, total } = muscleRows(threeWeeks, "volume", "2026-12-23", "all");
  expect(rows[0]).toMatchObject({ last: "400", avg: "250" });
  expect(rows[0]!.bars[1]).toMatchObject({ main: 400, helping: 0 });
  expect(total).toMatchObject({ last: "650", avg: "375" });
});

test("weeks of two years carry the year, and a range of this week alone has no numbers yet", () => {
  const years = muscles(["2026-12-28", {}], ["2027-01-04", {}]);
  expect(
    muscleRows(years, "sets", "2027-01-12", "all").total.bars.map(
      (bar) => bar.label,
    ),
  ).toEqual(["W53 2026", "W1 2027"]);
  expect(
    muscleRows(muscles(["2026-12-21", {}]), "sets", "2026-12-23", "all").total,
  ).toMatchObject({
    bars: [],
    last: "0",
    avg: "0.0",
  });
});

const record = (
  id: string,
  kind: string,
  data: Record<string, unknown>,
  extra: Partial<PulledRecord> = {},
): PulledRecord => ({
  id,
  kind,
  data,
  changed_at_ms: 1,
  approx: false,
  writer: "w",
  hidden: false,
  change_no: 1000,
  ...extra,
});

const at = (day: number, hour: number, minute: number) =>
  new Date(2026, 11, day, hour, minute).getTime();

/** A session and `count` sets spread from `from` to `to`. */
function logged(
  id: string,
  session: Record<string, unknown>,
  count: number,
  from: number,
  to: number,
  extra: Partial<PulledRecord> = {},
) {
  return [
    record(id, "session", session, extra),
    ...Array.from({ length: count }, (_, i) =>
      record(`${id}-${i}`, "set", {
        session_id: id,
        exercise_id: named("Deadlifts").id,
        weight_g: 60_000,
        reps: 8,
        logged_at_ms:
          count === 1
            ? from
            : Math.round(from + ((to - from) * i) / (count - 1)),
      }),
    ),
  ];
}

const routineB = named("Routine B").id;

test("session log rows", () => {
  const snapshot = buildSnapshot([
    ...seedRecords,
    ...logged("free", { day: "2026-12-14" }, 1, at(14, 18, 0), at(14, 18, 0)),
    ...logged(
      "b2",
      { routine_id: routineB, variant: 2, day: "2026-12-21" },
      14,
      at(21, 18, 2),
      at(21, 18, 54),
    ),
    ...logged("before", { day: "2026-12-01" }, 3, at(1, 18, 0), at(1, 18, 9)),
    record("empty", "session", { day: "2026-12-22" }),
  ]);
  expect(sessionLog(snapshot, "2026-12-07", "2026-12-27")).toEqual([
    {
      sessionId: "b2",
      date: "Mon 21 Dec",
      routine: "Routine B",
      variant: "B2",
      sets: 14,
      duration: "52 min",
      hidden: false,
    },
    {
      sessionId: "free",
      date: "Mon 14 Dec",
      routine: "Free session",
      variant: "",
      sets: 1,
      duration: "—",
      hidden: false,
    },
  ]);
});

test("a hidden session stays listed, with its sets", () => {
  const snapshot = buildSnapshot([
    ...seedRecords,
    ...logged("gone", { day: "2026-12-21" }, 2, at(21, 18, 0), at(21, 18, 4), {
      hidden: true,
      changed_at_ms: 2,
    }),
  ]);
  expect(sessionLog(snapshot, "2026-12-07", "2026-12-27")).toMatchObject([
    { sessionId: "gone", sets: 2, duration: "4 min", hidden: true },
  ]);
});

test("a log with a session of another year says the years", () => {
  const snapshot = buildSnapshot([
    ...seedRecords,
    ...logged("now", { day: "2026-12-21" }, 1, 1, 1),
    ...logged("old", { day: "2025-12-29" }, 1, 1, 1),
  ]);
  expect(sessionLog(snapshot, "", "2026-12-27").map((row) => row.date)).toEqual(
    ["Mon 21 Dec 2026", "Mon 29 Dec 2025"],
  );
});

test("consistency counts complete weeks, every training day and the counted sessions", () => {
  const week = (start: string, days: string[]) => ({
    start,
    days,
    count: days.length,
    fulfilled: days.length >= 2,
  });
  const reply: TrainingDaysReply = {
    range: "4w",
    target: 2,
    weeks: [
      week("2026-12-07", ["2026-12-07", "2026-12-09"]),
      week("2026-12-14", ["2026-12-14"]),
      week("2026-12-21", ["2026-12-21", "2026-12-22"]),
    ],
  };
  const snapshot = buildSnapshot([
    ...seedRecords,
    ...logged("a", { day: "2026-12-07" }, 2, 1, 2),
    ...logged("b", { day: "2026-12-21" }, 2, 1, 2),
    ...logged("hidden", { day: "2026-12-22" }, 2, 1, 2, {
      hidden: true,
      changed_at_ms: 2,
    }),
    ...logged("before", { day: "2026-12-01" }, 2, 1, 2),
    record("empty", "session", { day: "2026-12-22" }),
  ]);
  expect(consistency(reply, snapshot, "2026-12-23", "all")).toEqual({
    fulfilled: 1,
    completeWeeks: 2,
    trainingDays: 5,
    sessions: 2,
    target: 2,
  });
});

// As the device (`get_muscle_stats`): the range's count of complete weeks before this one.
test.each([
  ["4w", 4, "2026-11-23"],
  ["12w", 12, "2026-09-28"],
  ["6m", 26, "2026-06-22"],
  ["1y", 52, "2025-12-22"],
] as const)("%s is %i complete weeks and this one", (range, count, first) => {
  const weeks = rangeWeeks(
    [{ start: "2026-12-21" }],
    range,
    "2026-12-23",
    (start) => ({ start }),
  );
  expect(weeks).toHaveLength(count + 1);
  expect(weeks[0]!.start).toBe(first);
  expect(weeks.at(-1)!.start).toBe("2026-12-21");
});

// The oldest of the N weeks, one inside, and this week, whose sets count nowhere yet.
test.each([
  ["4w", "2026-11-23", "2026-11-16", "2.5"],
  ["12w", "2026-09-28", "2026-09-21", "0.8"],
] as const)(
  "the %s average divides by its complete weeks, as the device",
  (range, oldest, outside, avg) => {
    const reply = muscles(
      [outside, { back: sets(50) }],
      [oldest, { back: sets(4) }],
      ["2026-12-14", { back: sets(6) }],
      ["2026-12-21", { back: sets(9) }],
    );
    // 10 sets: 10 / 4 = 2.5, 10 / 12 = 0.83.
    expect(
      muscleRows(reply, "sets", "2026-12-23", range).rows[1],
    ).toMatchObject({ last: "6", avg });
  },
);

test("an average halfway rounds up, as the device", () => {
  const reply = muscles(
    ...Array.from(
      { length: 20 },
      (_, i): [string, MuscleGroupsReply["weeks"][number]["groups"]] => [
        new Date(Date.UTC(2026, 7, 3 + 7 * i)).toISOString().slice(0, 10),
        { back: sets(i === 0 ? 29 : 0) },
      ],
    ),
  );
  // 29 / 20 = 1.45.
  expect(muscleRows(reply, "sets", "2026-12-23", "all").rows[1]!.avg).toBe(
    "1.5",
  );
});

test.each([
  ["4w", 4, "2026-11-23"],
  ["12w", 12, "2026-09-28"],
] as const)(
  "%s consistency: fulfilled of its complete weeks, days with this week",
  (range, count, oldest) => {
    const week = (start: string, days: string[]) => ({
      start,
      days,
      count: days.length,
      fulfilled: days.length >= 2,
    });
    const reply: TrainingDaysReply = {
      range: "6m",
      target: 2,
      weeks: [
        week("2026-06-22", ["2026-06-22", "2026-06-23"]),
        week(oldest, [oldest, oldest]),
        week("2026-12-21", ["2026-12-21", "2026-12-22"]),
      ],
    };
    expect(
      consistency(reply, buildSnapshot(seedRecords), "2026-12-23", range),
    ).toMatchObject({
      fulfilled: 1,
      completeWeeks: count,
      trainingDays: 4,
    });
  },
);
