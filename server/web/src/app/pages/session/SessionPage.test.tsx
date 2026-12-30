import { act, screen, within } from '@testing-library/react';

import { FakeSocket } from '../../../../test/fakeSocket';
import { seedRecords } from '../../../../test/snapshot';
import { memoryStore } from '../../../model/localStore';
import { restoreServerOffset, serverNow } from '../../../model/serverClock';
import { hrefOf } from '../../router';

import {
  DEADLIFTS,
  id,
  logButton,
  MINUTE,
  NOON_23_DEC,
  open,
  outbox,
  pending,
  ROUTINE_B,
  row,
  runningNow,
  sessionOf,
  SHOULDER_PRESS,
  SKULL_CRUSHERS,
  trigger,
  sessionClock,
  weight,
  words,
} from './renderSession.test-helper';

sessionClock();

test('opens the suggested routine not started', async () => {
  await open();
  expect(screen.getByText(words.notStarted)).toBeInTheDocument();
  expect(screen.queryByText(words.inProgress)).not.toBeInTheDocument();
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
  // The first exercise with sets left.
  expect(screen.getByRole('heading', { level: 2, name: 'Deadlifts' })).toBeInTheDocument();
  expect(row('Deadlifts, 0 of 3 sets, shown')).toHaveAttribute('aria-current', 'true');
  expect(screen.getByText('SET 1 OF 3')).toBeInTheDocument();
  expect(logButton(1)).toBeEnabled();
  // Open all the same: its item says there is nothing to undo.
  expect(trigger()).not.toHaveAttribute('aria-disabled');
  expect(screen.getByRole('radio', { name: 'B1' })).toBeChecked();
  // The variant's exercises, tagged.
  expect(row('Skull crushers, B1, 0 of 3 sets')).toBeInTheDocument();
});

test('LOG SET writes a session and a set through the outbox, at server time', async () => {
  // This browser's clock is 90 s behind the server's.
  restoreServerOffset(90_000);
  const { user } = await open();
  await user.click(row('Shoulder press, 0 of 3 sets'));
  await user.click(screen.getByRole('button', { name: words.raiseWeight }));
  await user.click(logButton(1));
  const writes = pending();
  expect(writes.map((w) => w.kind)).toEqual(['session', 'set']);
  const [session, set] = writes;
  const at = NOON_23_DEC + 90_000;
  expect(serverNow()).toBe(at);
  expect(session!.patch).toMatchObject({ routine_id: ROUTINE_B, variant: 1, started_at_ms: at, day: '2026-12-23' });
  expect(set!.patch).toMatchObject({
    session_id: session!.id,
    exercise_id: SHOULDER_PRESS,
    set_no: 1,
    weight_g: 250,
    reps: 10,
    logged_at_ms: at,
  });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  expect(screen.getByText('SET 2 OF 3')).toBeInTheDocument();
  expect(logButton(2)).toBeInTheDocument();
  expect(trigger()).not.toHaveAttribute('aria-disabled');
  // Typed values stay with the exercise.
  expect(weight()).toHaveAttribute('aria-valuenow', '250');
});

test('a double tap on LOG SET logs one set', async () => {
  const { user } = await open();
  await user.click(logButton(1));
  act(() => vi.advanceTimersByTime(300));
  await user.click(logButton(2));
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(1);
  act(() => vi.advanceTimersByTime(699));
  await user.click(logButton(2));
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(1);
  act(() => vi.advanceTimersByTime(1));
  await user.click(logButton(2));
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(2);
});

test('LOG SET is inert while its write is on its way to the store', async () => {
  const store = memoryStore();
  let release = () => {};
  const merge = store.mergePending.bind(store);
  const held = vi.spyOn(store, 'mergePending').mockImplementation(
    (writes, nowMs) => new Promise((resolve) => (release = () => resolve(merge(writes, nowMs)))),
  );
  const { user } = await open({ store });
  await user.click(logButton(1));
  await user.click(logButton(1));
  expect(held).toHaveBeenCalledTimes(1);
  await act(async () => release());
  expect(pending().filter((w) => w.kind === 'set')).toHaveLength(1);
});

test('a write the store refuses logs nothing and keeps the form', async () => {
  const store = memoryStore();
  const refusal = new Error('closed');
  vi.spyOn(store, 'mergePending').mockRejectedValue(refusal);
  const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
  const { user } = await open({ store });
  await user.click(screen.getByRole('button', { name: words.raiseWeight }));
  await user.click(logButton(1));
  expect(pending()).toHaveLength(0);
  expect(screen.getByText(words.notStarted)).toBeInTheDocument();
  expect(weight()).toHaveAttribute('aria-valuenow', '250');
  expect(logButton(1)).toBeEnabled();
  expect(warn).toHaveBeenCalledWith(expect.any(String), refusal);
});

test('the form starts at the carried weight', async () => {
  const yesterday = NOON_23_DEC - 86_400_000;
  await open({ records: sessionOf(100, yesterday, [{ exercise: DEADLIFTS, weightG: 14_000, reps: 6 }]) });
  expect(weight()).toHaveAttribute('aria-valuenow', '14000');
  expect(weight()).toHaveTextContent('14');
  expect(screen.getByRole('spinbutton', { name: words.reps })).toHaveAttribute('aria-valuenow', '6');
});

test("UNDO SET 2 hides the exercise's last set", async () => {
  const records = runningNow([
    { exercise: DEADLIFTS, weightG: 10_000, reps: 8 },
    { exercise: DEADLIFTS, weightG: 12_000, reps: 7 },
  ]);
  const { user } = await open({ records, href: '/session' });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  await user.click(row('Deadlifts, 2 of 3 sets, shown'));
  expect(screen.getByText('SET 3 OF 3')).toBeInTheDocument();
  await user.click(trigger());
  await user.click(screen.getByRole('menuitem', { name: 'Undo set 2, 12 kg × 7' }));
  expect(pending()).toEqual([expect.objectContaining({ id: id(502), kind: 'set', patch: {}, hidden: true })]);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
  expect(screen.getByText('SET 2 OF 3')).toBeInTheDocument();
});

test('with no set of the exercise yet, the menu opens on a greyed UNDO SET that says why', async () => {
  const { user } = await open();
  expect(trigger()).not.toHaveAttribute('aria-disabled');
  await user.click(trigger());
  const undo = screen.getByRole('menuitem', { name: words.undoSetNone });
  expect(undo).toHaveAttribute('aria-disabled', 'true');
  expect(undo).toHaveAccessibleDescription(words.nothingToUndo);
  expect(undo).toHaveFocus();
  // It does nothing and the menu stays.
  await user.click(undo);
  expect(pending()).toEqual([]);
  expect(screen.getByRole('menu')).toBeInTheDocument();
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
});

test('with a set, the undo item has no description', async () => {
  const { user } = await open({ records: runningNow([{ exercise: DEADLIFTS, weightG: 10_000, reps: 8 }]), href: '/session' });
  await user.click(row('Deadlifts, 1 of 3 sets, shown'));
  await user.click(trigger());
  const undo = screen.getByRole('menuitem', { name: 'Undo set 1, 10 kg × 8' });
  expect(undo).not.toHaveAttribute('aria-disabled');
  expect(undo).not.toHaveAccessibleDescription();
  expect(screen.queryByText(words.nothingToUndo)).toBeNull();
});

test('a session that waits only in the outbox is the running one when the page opens', async () => {
  // Logged with no signal, then the tab reloaded: the replica holds none of it, the store's outbox all of it.
  const store = memoryStore();
  const [session, ...sets] = runningNow([{ exercise: DEADLIFTS }]);
  await store.mergePending(
    [session!, ...sets].map((r) => ({ id: r.id, kind: r.kind as 'set' | 'session', patch: r.data })),
    NOON_23_DEC - MINUTE,
  );
  await open({ store, href: '/session' });
  expect(location.pathname).toBe('/session');
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  expect(row('Deadlifts, 1 of 3 sets, shown')).toBeInTheDocument();
});

test("the running session's routine opens the running session, on its own variant", async () => {
  const records = runningNow([{ exercise: DEADLIFTS }], 2);
  await open({ records, href: hrefOf({ name: 'session', routineId: ROUTINE_B, variant: 1 }) });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  expect(screen.getByRole('radio', { name: 'B2' })).toBeChecked();
  expect(row('Deadlifts, 1 of 3 sets, shown')).toBeInTheDocument();
  expect(row('Decline press, B2, 0 of 3 sets')).toBeInTheDocument();
});

test("the variant before the first set picks the session's variant", async () => {
  const { user } = await open();
  await user.click(screen.getByRole('radio', { name: 'B2' }));
  expect(location.search).toBe(`?routine=${ROUTINE_B}&variant=2`);
  expect(screen.getByRole('radio', { name: 'B2' })).toBeChecked();
  expect(row('Decline press, B2, 0 of 3 sets')).toBeInTheDocument();
  expect(screen.queryByRole('button', { name: /^Skull crushers/ })).not.toBeInTheDocument();
  await user.click(logButton(1));
  expect(pending()[0]!.patch).toMatchObject({ variant: 2 });
});

test('the variant of a running session writes it', async () => {
  const { user } = await open({ records: runningNow([{ exercise: DEADLIFTS }]), href: '/session' });
  await user.click(screen.getByRole('radio', { name: 'B2' }));
  expect(pending()).toEqual([expect.objectContaining({ id: id(500), kind: 'session', patch: { variant: 2 } })]);
  expect(screen.getByRole('radio', { name: 'B2' })).toBeChecked();
  expect(row('Decline press, B2, 0 of 3 sets')).toBeInTheDocument();
});

test('a logged exercise of the other variant stays last with its tag', async () => {
  const records = runningNow([{ exercise: SKULL_CRUSHERS }, { exercise: SKULL_CRUSHERS }], 2);
  await open({ records, href: '/session' });
  const names = within(screen.getByRole('list')).getAllByRole('button').map((each) => each.getAttribute('aria-label'));
  expect(names).toEqual([
    'Deadlifts, 0 of 3 sets, shown',
    'Shoulder press, 0 of 3 sets',
    'Decline press, B2, 0 of 3 sets',
    'Bent-over rows, B2, 0 of 3 sets',
    'Sit-ups, B2, 0 of 3 sets',
    'Dumbbell reverse raises, 0 of 3 sets',
    'Standing calf raises, 0 of 3 sets',
    'Skull crushers, B1, 2 of 3 sets',
  ]);
});

test('a routine gone lists the logged exercises', async () => {
  const routine = seedRecords.find((r) => r.id === ROUTINE_B)!;
  const deleted = { ...routine, hidden: true, change_no: 5000 };
  await open({ records: [deleted, ...runningNow([{ exercise: SHOULDER_PRESS }, { exercise: DEADLIFTS }])], href: '/session' });
  const names = within(screen.getByRole('list')).getAllByRole('button').map((each) => each.getAttribute('aria-label'));
  expect(names).toEqual(['Shoulder press, 1 of 3 sets, shown', 'Deadlifts, 1 of 3 sets']);
  expect(screen.queryByRole('radiogroup')).not.toBeInTheDocument();
  // A deleted routine still names the session.
  expect(screen.getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
});

test('a routine the records do not hold: the state is the title', async () => {
  await open({ records: sessionOf(500, NOON_23_DEC - 2 * MINUTE, [{ exercise: DEADLIFTS }], 1, id(9)), href: '/session' });
  expect(screen.getByRole('heading', { level: 1, name: words.inProgress })).toBeInTheDocument();
  expect(screen.getAllByText(words.inProgress)).toHaveLength(1);
  expect(row('Deadlifts, 1 of 3 sets, shown')).toBeInTheDocument();
});

test('/session with no running session goes to the dashboard', async () => {
  // Its last set is past the session gap (2 h).
  await open({ records: sessionOf(100, NOON_23_DEC - 3 * 3_600_000, [{ exercise: DEADLIFTS }]), href: '/session' });
  expect(location.pathname).toBe('/');
  expect(screen.getByText('dashboard')).toBeInTheDocument();
});

test('the running session ends when the gap passes: /session goes to the dashboard', async () => {
  await open({ records: runningNow([{ exercise: DEADLIFTS }]), href: '/session' });
  expect(screen.getByText(words.inProgress)).toBeInTheDocument();
  await act(() => vi.advanceTimersByTimeAsync(2 * 3_600_000));
  expect(location.pathname).toBe('/');
});

test('past the plan the label reads SET 4', async () => {
  const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
  const { user } = await open({ records, href: '/session' });
  // Done: the first with sets left is shown, until Deadlifts is tapped.
  expect(row('Shoulder press, 0 of 3 sets, shown')).toBeInTheDocument();
  await user.click(row('Deadlifts, 3 of 3 sets'));
  expect(screen.getByText('SET 4')).toBeInTheDocument();
  expect(logButton(4)).toBeInTheDocument();
});

test('after an UNDO of a last set, logging it again moves on to the next exercise (F10)', async () => {
  const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
  const { user } = await open({ records, href: '/session' });
  expect(row('Shoulder press, 0 of 3 sets, shown')).toBeInTheDocument();
  await user.click(row('Deadlifts, 3 of 3 sets'));
  await user.click(trigger());
  await user.click(screen.getByRole('menuitem', { name: 'Undo set 3, 10 kg × 8' }));
  expect(row('Deadlifts, 2 of 3 sets, shown')).toBeInTheDocument();
  expect(screen.getByText('SET 3 OF 3')).toBeInTheDocument();
  await user.click(logButton(3));
  expect(row('Shoulder press, 0 of 3 sets, shown')).toBeInTheDocument();
  expect(logButton(1)).toBeInTheDocument();
});

test('an UNDO of a set that leaves sets to do keeps the row after the next set', async () => {
  const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
  const { user } = await open({ records, href: '/session' });
  await user.click(trigger());
  await user.click(screen.getByRole('menuitem', { name: 'Undo set 2, 10 kg × 8' }));
  await user.click(logButton(2));
  expect(row('Deadlifts, 2 of 3 sets, shown')).toBeInTheDocument();
});

describe('widths', () => {
  test.each([390, 1280])('%i px: one segmented variant switch in the header', async (width) => {
    await open({ width });
    const switches = screen.getAllByRole('radiogroup');
    expect(switches).toHaveLength(1);
    const header = document.querySelector(width === 390 ? '[data-part="bar"]' : '[data-part="header"]')!;
    expect(header).toContainElement(switches[0]!);
    expect(switches[0]).toHaveAccessibleName(width === 390 ? words.variantLabel : words.variant);
  });

  test("the phone header's chevron is read out \"Home\" before the first set", async () => {
    const { user } = await open({ width: 390 });
    const bar = document.querySelector<HTMLElement>('[data-part="bar"]')!;
    const home = within(bar).getByRole('link', { name: words.homeLabelNotStarted });
    expect(home).toHaveAttribute('href', '/');
    // The chevron alone (owner 2026-12-27): no word, named from copy.
    expect(home).toHaveAttribute('data-label-hidden');
    expect(home).not.toHaveTextContent(words.home);
    expect(within(bar).getByText(words.notStarted)).toBeInTheDocument();
    expect(within(bar).getByRole('heading', { level: 1, name: 'Routine B' })).toBeInTheDocument();
    await user.click(logButton(1));
    expect(within(bar).getByRole('link', { name: words.homeLabel })).toBeInTheDocument();
  });

  test('390 px: the list scrolls in the room left and the form stays under it', async () => {
    await open({ width: 390 });
    const page = document.querySelector('[data-component="SbPage"]')!;
    expect(page).toHaveAttribute('data-height', 'full');
    const layout = page.querySelector('[data-layout="stacked"]')!;
    const scroller = layout.querySelector('[data-component="SbScroll"]')!;
    expect(scroller).toContainElement(screen.getByRole('list', { name: words.exercisesLabel }));
    // LOG SET is outside the scroller, under the room the list and the form share.
    expect(scroller).not.toContainElement(logButton(1));
    expect(layout.lastElementChild).toContainElement(logButton(1));
  });

  test.each([908, 1024, 1280])('%i px keeps the list and the form side by side', async (width) => {
    await open({ width });
    const layout = document.querySelector('[data-layout]')!;
    expect(layout).toHaveAttribute('data-layout', 'columns');
    expect(layout.children).toHaveLength(2);
    expect(layout.children[0]).toContainElement(screen.getByRole('heading', { level: 2, name: words.exercises }));
    expect(layout.children[1]).toContainElement(logButton(1));
  });
});

test('below 900 px the state that is the title stands in the bar', async () => {
  const records = sessionOf(500, NOON_23_DEC - 2 * MINUTE, [{ exercise: DEADLIFTS }], 1, id(9));
  await open({ records, href: '/session', width: 390 });
  const heading = screen.getByRole('heading', { level: 1, name: words.inProgress });
  expect(heading.closest('[data-part="bar"]')).toHaveAttribute('data-title-placement', 'bar');
});

test('over plain HTTP, where the screen cannot be kept on, the page says nothing of it', async () => {
  vi.stubGlobal('isSecureContext', false);
  await open();
  expect(screen.queryByText(/screen may sleep/i)).not.toBeInTheDocument();
});

test('a browser that keeps the screen on says nothing of it', async () => {
  vi.stubGlobal('isSecureContext', true);
  const lock = { released: false, addEventListener: () => {}, release: () => Promise.resolve() };
  const request = vi.fn(() => Promise.resolve(lock));
  Object.defineProperty(navigator, 'wakeLock', { value: { request }, configurable: true });
  await open();
  expect(request).toHaveBeenCalledWith('screen');
  expect(screen.queryByText(/screen may sleep/i)).not.toBeInTheDocument();
  delete (navigator as { wakeLock?: unknown }).wakeLock;
});

test('a layer closed again leaves no row pinned: the page still moves on to the next exercise', async () => {
  const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
  const { user } = await open({ records, href: '/session' });
  await user.click(screen.getByRole('button', { name: words.howTo.open('Deadlifts') }));
  await user.click(screen.getByRole('button', { name: words.howTo.close }));
  // The third of three: Deadlifts is done, and no row was tapped.
  await user.click(logButton(3));
  expect(row('Shoulder press, 0 of 3 sets, shown')).toBeInTheDocument();
});

test('a layer closed again keeps the row that was tapped', async () => {
  const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
  const { user } = await open({ records, href: '/session' });
  await user.click(row('Deadlifts, 2 of 3 sets, shown'));
  await user.click(screen.getByRole('button', { name: words.howTo.open('Deadlifts') }));
  await user.click(screen.getByRole('button', { name: words.howTo.close }));
  await user.click(logButton(3));
  expect(row('Deadlifts, 3 of 3 sets, shown')).toBeInTheDocument();
});

test('without IndexedDB the session page says "This browser can\'t keep sets while offline."', async () => {
  await open();
  expect(screen.getByText("This browser can't keep sets while offline.")).toBeInTheDocument();
});

test('with IndexedDB it says nothing of it', async () => {
  await open({ store: { ...memoryStore(), durable: true } });
  expect(screen.queryByText("This browser can't keep sets while offline.")).not.toBeInTheDocument();
});

describe('the shown live state', () => {
  const ROUTINE_A = '1a09f4c29bea4781fd72169b600ea0cd';
  /** The server's `live` message; its change number is past the page's cursor (9999), as before a pull. */
  const live = (session: Record<string, unknown> | null, changeNo = 10_001) => ({
    type: 'live',
    db_id: 'd',
    change_no: changeNo,
    server_time_ms: NOON_23_DEC,
    session,
  });
  const liveSession = (over: Record<string, unknown> = {}) => ({
    id: id(500),
    twins: [],
    routine_id: ROUTINE_B,
    variant: 1,
    started_at_ms: NOON_23_DEC - 2 * MINUTE,
    ends_at_ms: NOON_23_DEC + 120 * MINUTE,
    last_set: { id: id(777), exercise_id: DEADLIFTS, logged_at_ms: NOON_23_DEC - 10_000 },
    rest: { set_id: id(777), ends_at_ms: NOON_23_DEC + 80_000, total_ms: 90_000 },
    next: { exercise_id: DEADLIFTS, set_no: 3 },
    ...over,
  });
  const say = (message: unknown) =>
    act(async () => {
      FakeSocket.last().open();
      FakeSocket.last().send(message);
    });
  const timer = () => screen.getByRole('timer');
  const resting = () => sessionOf(500, NOON_23_DEC - 38_000, [{ exercise: DEADLIFTS }]);

  test('the countdown follows a live message from the board without a pull', async () => {
    // The page holds set 1 of Deadlifts, 38 s ago: 0:52 left of its rest.
    await open({ records: resting(), href: '/session' });
    expect(timer()).toHaveTextContent('0:52');
    // The board logged set 2 ten seconds ago; the page has not pulled it.
    await say(live(liveSession()));
    expect(timer()).toHaveTextContent('1:20');
    // The stream drops: the page's own decision again.
    await act(async () => FakeSocket.last().drop());
    expect(timer()).toHaveTextContent('0:52');
  });

  test("LOG SET right after a live message, before its pull, shows the new set's rest", async () => {
    const { user } = await open({ records: resting(), href: '/session' });
    await say(live(liveSession()));
    await user.click(logButton(2));
    expect(timer()).toHaveTextContent('1:30');
    expect(pending().map((w) => w.kind)).toEqual(['set']);
  });

  test("a set of the live session's routine joins the canonical session; another routine starts its own", async () => {
    // The page holds a session of Routine B; the server says the canonical one is an earlier twin it has not pulled.
    const { user } = await open({ records: resting(), href: '/session' });
    await say(live(liveSession({ id: id(400), twins: [id(500)] })));
    await user.click(logButton(2));
    expect(pending()).toEqual([
      expect.objectContaining({ kind: 'set', patch: expect.objectContaining({ session_id: id(400), set_no: 2 }) }),
    ]);
  });

  test('another routine starts its own session beside the live one', async () => {
    const { user } = await open({
      records: resting(),
      href: hrefOf({ name: 'session', routineId: ROUTINE_A, variant: 1 }),
    });
    await say(live(liveSession()));
    await user.click(logButton(1));
    expect(pending().map((w) => w.kind)).toEqual(['session', 'set']);
    expect(pending()[0]!.patch).toMatchObject({ routine_id: ROUTINE_A });
  });
});

describe('following a later set logged elsewhere', () => {
  const live = (session: Record<string, unknown>) => ({
    type: 'live',
    db_id: 'd',
    change_no: 10_001,
    server_time_ms: NOON_23_DEC,
    session,
  });
  /** The board's set of `exercise`, ten seconds ago, in session 500 of Routine B; the server's next is `next`. */
  const boardSet = (exercise: string, next: string) => ({
    id: id(500),
    twins: [],
    routine_id: ROUTINE_B,
    variant: 1,
    started_at_ms: NOON_23_DEC - 2 * MINUTE,
    ends_at_ms: NOON_23_DEC + 120 * MINUTE,
    last_set: { id: id(777), exercise_id: exercise, logged_at_ms: NOON_23_DEC - 10_000 },
    rest: { set_id: id(777), ends_at_ms: NOON_23_DEC + 80_000, total_ms: 90_000 },
    next: { exercise_id: next, set_no: 1 },
  });
  const say = (message: unknown) =>
    act(async () => {
      FakeSocket.last().open();
      FakeSocket.last().send(message);
    });
  /** The row whose form is shown. */
  const shownRow = () => screen.getByRole('button', { name: /, shown$/ });
  const resting = () => sessionOf(500, NOON_23_DEC - 38_000, [{ exercise: DEADLIFTS }]);

  test('a later set logged on the board moves the selection to next (typed weight of A kept)', async () => {
    const { user } = await open({ records: resting(), href: '/session' });
    expect(shownRow()).toHaveAccessibleName(/^Deadlifts,/);
    await user.click(screen.getByRole('button', { name: words.raiseWeight }));
    const typed = weight().getAttribute('aria-valuenow');
    await say(live(boardSet(DEADLIFTS, SHOULDER_PRESS)));
    expect(shownRow()).toHaveAccessibleName(/^Shoulder press,/);
    await user.click(row(/^Deadlifts/));
    expect(weight()).toHaveAttribute('aria-valuenow', typed);
  });

  test('a set logged in another tab of this browser moves it too', async () => {
    await open({ records: resting(), href: '/session' });
    expect(shownRow()).toHaveAccessibleName(/^Deadlifts,/);
    // The other tab's set reaches this tab's outbox as a waiting write this page did not make.
    const data = {
      session_id: id(500),
      exercise_id: SHOULDER_PRESS,
      set_no: 1,
      weight_g: 10_000,
      reps: 8,
      logged_at_ms: NOON_23_DEC - 5_000,
    };
    await act(async () => outbox.enqueue([{ id: id(888), kind: 'set', patch: data }]));
    expect(shownRow()).toHaveAccessibleName(/^Shoulder press,/);
  });

  test('an undo here does not move it', async () => {
    const records = runningNow([{ exercise: DEADLIFTS }, { exercise: SHOULDER_PRESS }]);
    const { user } = await open({ records, href: '/session' });
    await user.click(row(/^Shoulder press/));
    await user.click(trigger());
    await user.click(screen.getByRole('menuitem', { name: 'Undo set 1, 10 kg × 8' }));
    expect(shownRow()).toHaveAccessibleName(/^Shoulder press,/);
  });

  test('the first load does not move it, nor does a reload', async () => {
    // The server's next would be Shoulder press (its row is open); the page opens on its own rule's row.
    const records = sessionOf(500, NOON_23_DEC - 38_000, [{ exercise: SHOULDER_PRESS }]);
    const first = await open({ records, href: '/session' });
    expect(shownRow()).toHaveAccessibleName(/^Deadlifts,/);
    first.unmount();
    await open({ records, href: '/session' });
    expect(shownRow()).toHaveAccessibleName(/^Deadlifts,/);
  });

  test("a set logged here keeps the page's own rule", async () => {
    const records = runningNow([{ exercise: DEADLIFTS }, { exercise: DEADLIFTS }]);
    const { user } = await open({ records, href: '/session' });
    await user.click(row(/^Deadlifts/));
    await user.click(logButton(3));
    // The tapped row stays, done: the server's next (Shoulder press) does not take it away.
    expect(shownRow()).toHaveAccessibleName(/^Deadlifts,/);
  });
});
