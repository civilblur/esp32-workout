import { seedRecords, snapshotOf } from '../../../../test/snapshot';
import type { ExerciseSeriesReply } from '../../../api/types';
import { buildSnapshot } from '../../../model/replica';
import { exerciseCard, exerciseOrder, pointDetail, rangeLabel } from './statsModel';

type Point = ExerciseSeriesReply['points'][number];

const point = (day: string, weight_g: number, reps: number): Point => ({
  day,
  weight_g,
  reps,
  volume_g: weight_g * reps,
  best: false,
  session_id: null,
});

const series = (points: Point[], sessions = points.length): ExerciseSeriesReply => ({
  exercise_id: 'e',
  name: 'Deadlifts',
  range: '12w',
  sessions,
  bucket: 'session',
  points,
});

const named = (name: string) => seedRecords.find((r) => r.data.name === name)!;

test('range label matches the mockup', () => {
  expect(rangeLabel('12w', '2026-12-23', '2026-09-28')).toBe('28 Sep to 23 Dec 2026');
});

test('a range across years names both', () => {
  expect(rangeLabel('1y', '2026-12-23', '2025-12-29')).toBe('29 Dec 2025 to 23 Dec 2026');
});

test('exercise card numbers', () => {
  const card = exerciseCard(series([point('2026-09-28', 52_500, 8), point('2026-12-21', 60_000, 8)], 11), 'barbell');
  expect(card).toEqual({ big: '60', unit: 'KG', reps: '8', change: '+7.5', changeUnit: 'KG', count: '11' });
});

test('a dumbbell card reads KG EACH', () => {
  const two = series([point('2026-09-28', 14_000, 10), point('2026-12-21', 14_000, 12)]);
  expect(exerciseCard(two, 'dumbbell')).toMatchObject({ big: '14', unit: 'KG EACH', change: '+0', changeUnit: 'KG' });
});

test('one point has no change', () => {
  const card = exerciseCard(series([point('2026-12-21', 14_000, 12)]), 'dumbbell');
  expect(card).toMatchObject({ change: '–', changeUnit: '' });
});

test('a lighter latest set shows a minus change', () => {
  const card = exerciseCard(series([point('2026-09-28', 60_000, 8), point('2026-12-21', 57_500, 8)]), 'barbell');
  expect(card!.change).toBe('−2.5');
});

test('a bodyweight exercise without added weight counts reps', () => {
  const card = exerciseCard(series([point('2026-09-28', 0, 15), point('2026-12-21', 0, 20)]), 'bodyweight');
  expect(card).toMatchObject({ big: '20', unit: 'REPS', reps: '', change: '+5', changeUnit: 'REPS' });
});

test('no points, no card', () => {
  expect(exerciseCard(series([]), 'barbell')).toBeNull();
});

test('cards come in routine order, a shared exercise at its first place', () => {
  const snapshot = buildSnapshot(seedRecords);
  const listed = ['Deadlifts', 'Standing calf raises', 'Front squats'].map((name) => ({ exercise_id: named(name).id }));
  expect(exerciseOrder(snapshot, listed).map((entry) => entry.exercise_id)).toEqual(
    ['Front squats', 'Standing calf raises', 'Deadlifts'].map((name) => named(name).id),
  );
});

test('a session without a routine is a free session, an unknown one says nothing', () => {
  const session = {
    id: 's',
    hidden: false,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    routineId: null,
    variant: null,
    startedAtMs: null,
    day: '2026-12-21',
  };
  const snapshot = snapshotOf({ sessions: [session] });
  expect(pointDetail(snapshot, 's')).toBe('Free session');
  expect(pointDetail(snapshot, 'other')).toBeUndefined();
  expect(pointDetail(snapshot, null)).toBeUndefined();
});
