import { act, screen } from '@testing-library/react';

import { fakeAudio } from '../settings/fakeAudio.test-helper';
import { resetAudioContextForTest } from '../settings/sounds';
import { copy } from '../../copy';
import {
  DEADLIFTS,
  id,
  logButton,
  NOON_23_DEC,
  open,
  pending,
  row,
  sessionOf,
  stored,
  sessionClock,
  words,
} from './renderSession.test-helper';

sessionClock();
beforeEach(() => resetAudioContextForTest());

/** A session whose one set (Deadlifts, record 501, a 1:30 rest) was logged `agoMs` ago. */
const resting = (agoMs: number) => sessionOf(500, NOON_23_DEC - agoMs, [{ exercise: DEADLIFTS }]);
const openResting = (agoMs: number) => open({ records: resting(agoMs), href: '/session' });
const timer = () => screen.getByRole('timer');
const addMinute = () => screen.queryByRole('button', { name: words.addMinuteLabel(2) });
const line = () => timer().querySelector<HTMLElement>('[data-part="progress"]')!;
const later = (ms: number) => act(() => vi.advanceTimersByTimeAsync(ms));

test('counts down from the last set', async () => {
  await openResting(38_000);
  expect(timer()).toHaveTextContent('0:52');
  expect(timer()).toHaveAccessibleName('52 seconds until set 2, of a 1 minute 30 rest');
  expect(line().style.width).toBe('42.2%');
  await later(1015);
  expect(timer()).toHaveTextContent('0:51');
});

test('+1 MIN enqueues one rest change and no session write', async () => {
  const { user } = await openResting(38_000);
  await user.click(addMinute()!);
  expect(pending()).toEqual([
    expect.objectContaining({
      kind: 'rest_change',
      patch: { session_id: id(500), set_id: id(501), add_ms: 60_000 },
    }),
  ]);
  expect(pending()[0]!.id).toMatch(/^[0-9a-f]{32}$/);
  expect(pending()[0]!.id).not.toBe(id(500));
  // A second tap: a second record, both counted.
  await user.click(addMinute()!);
  expect(pending().map((w) => w.kind)).toEqual(['rest_change', 'rest_change']);
  expect(timer()).toHaveTextContent('2:52');
});

test('+1 MIN offline shows at once', async () => {
  const { user } = await openResting(38_000); // the server never answers this page's writes
  await user.click(addMinute()!);
  expect(timer()).toHaveTextContent('1:52');
  expect(timer()).toHaveAccessibleName('1 minute 52 seconds until set 2, of a 2 minute 30 rest');
});

test('a +1 MIN the store refuses changes nothing', async () => {
  const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
  const { user, replica } = await openResting(38_000);
  vi.spyOn(replica.store, 'mergePending').mockRejectedValue(new Error('closed'));
  await user.click(addMinute()!);
  expect(timer()).toHaveTextContent('0:52');
  expect(warn).toHaveBeenCalled();
});

test('counts up in the accent at the end and +1 MIN goes', async () => {
  await openResting(98_000);
  expect(timer()).toHaveTextContent('+0:08');
  expect(timer()).toHaveAccessibleName('Rest over 8 seconds ago, set 2 is up');
  expect(screen.getByText('+0:08')).toHaveClass('text-sb-accent-strong');
  expect(line().style.width).toBe('100%');
  expect(addMinute()).not.toBeInTheDocument();
  expect(screen.queryByText(words.tapForAlarm)).not.toBeInTheDocument();
});

test('gone past 9:59 over', async () => {
  await openResting(90_000 + 599_000);
  expect(timer()).toHaveTextContent('+9:59');
  await later(1015); // the redraw comes 15 ms after the turn
  expect(screen.queryByRole('timer')).not.toBeInTheDocument();
});

test('no rest before the first set', async () => {
  await open();
  expect(screen.queryByRole('timer')).not.toBeInTheDocument();
});

test('the next set ends the rest', async () => {
  const { user } = await openResting(98_000);
  await user.click(row(/^Deadlifts/));
  await user.click(logButton(2));
  expect(timer()).toHaveTextContent('1:30');
  expect(pending().map((w) => w.kind)).toEqual(['set']);
});

test('a pulled rest change moves the readout', async () => {
  const records = resting(38_000);
  const change = stored(502, 'rest_change', { session_id: id(500), set_id: id(501), add_ms: 60_000 }, NOON_23_DEC - 10_000);
  await open({ records: [...records, change], href: '/session' });
  expect(timer()).toHaveTextContent('1:52');
  const hidden = { ...change, hidden: true };
  await open({ records: [...records, hidden], href: '/session' });
  expect(screen.getAllByRole('timer').at(-1)).toHaveTextContent('0:52');
});

test('RestBlock redraws 15 ms after the turn', async () => {
  await openResting(29_000); // 61 000 ms left
  expect(timer()).toHaveTextContent('1:01');
  await later(1000);
  expect(timer()).toHaveTextContent('1:01'); // the turn has come, the redraw not yet
  await later(15);
  expect(timer()).toHaveTextContent('1:00');
});

test('a pulled rest end moves the countdown', async () => {
  const [session, set] = resting(38_000);
  const rest = { set_id: id(501), ends_at_ms: NOON_23_DEC + 112_000 };
  const moved = stored(500, 'session', { ...session!.data, rest }, NOON_23_DEC - 38_000);
  await open({ records: [moved, set!], href: '/session' });
  expect(timer()).toHaveTextContent('1:52');
  expect(timer()).toHaveAccessibleName('1 minute 52 seconds until set 2, of a 2 minute 30 rest');
});

test('the tap line shows under the countdown until a tap turns sound on', async () => {
  const audio = fakeAudio();
  vi.stubGlobal(
    'AudioContext',
    class {
      constructor() {
        return Object.assign(audio.context, { state: 'running', addEventListener: () => {} });
      }
    },
  );
  const { user } = await openResting(38_000);
  expect(timer()).toHaveTextContent(copy.session.tapForAlarm);
  expect(audio.voices()).toEqual([]);
  await user.click(screen.getByRole('heading', { level: 2, name: 'Deadlifts' }));
  // Not read or seen any more; its room stays (the next test).
  expect(screen.getByText(copy.session.tapForAlarm)).toHaveClass('invisible');
  expect(screen.getByText(copy.session.tapForAlarm)).toHaveAttribute('aria-hidden', 'true');
  // It rings from the rest's end for the default 10 s, a chime every 2 s.
  expect(audio.voices().map((v) => v.from)).toEqual([52, 54, 56, 58, 60]);
});

test('the tap that turns sound on also does what it hit, and nothing under the finger moves (F01)', async () => {
  const audio = fakeAudio();
  vi.stubGlobal(
    'AudioContext',
    class {
      constructor() {
        return Object.assign(audio.context, { state: 'running', addEventListener: () => {} });
      }
    },
  );
  const { user } = await openResting(38_000);
  const reps = () => screen.getByRole('spinbutton', { name: words.reps });
  const before = Number(reps().getAttribute('aria-valuenow'));
  const hint = screen.getByText(copy.session.tapForAlarm);
  await user.click(screen.getByRole('button', { name: words.fewerReps }));
  expect(reps()).toHaveAttribute('aria-valuenow', String(before - 1));
  // The line is still there, unseen: a phone's tap lands where the finger went down, so nothing may move up under it.
  expect(screen.getByText(copy.session.tapForAlarm)).toBe(hint);
  expect(hint).toHaveClass('invisible');
  // +1 MIN moves the end, not the rest: the room stays (review M9).
  await user.click(screen.getByRole('button', { name: words.addMinuteLabel(2) }));
  expect(screen.getByText(copy.session.tapForAlarm)).toBe(hint);
  // The next rest has no tap line to keep.
  await user.click(logButton(2));
  expect(timer()).toHaveTextContent('1:30');
  expect(screen.queryByText(copy.session.tapForAlarm)).not.toBeInTheDocument();
});
