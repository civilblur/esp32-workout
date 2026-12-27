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
  await later(1000);
  expect(timer()).toHaveTextContent('0:51');
});

test('+1 MIN writes rest.ends_at_ms', async () => {
  const { user } = await openResting(38_000);
  await user.click(addMinute()!);
  expect(pending()).toEqual([
    expect.objectContaining({
      id: id(500),
      kind: 'session',
      patch: { rest: { set_id: id(501), ends_at_ms: NOON_23_DEC + 52_000 + 60_000 } },
    }),
  ]);
  expect(timer()).toHaveTextContent('1:52');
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
  await later(1000);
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
  expect(timer()).not.toHaveTextContent(copy.session.tapForAlarm);
  // It rings from the rest's end for the default 10 s, a chime every 2 s.
  expect(audio.voices().map((v) => v.from)).toEqual([52, 54, 56, 58, 60]);
});
