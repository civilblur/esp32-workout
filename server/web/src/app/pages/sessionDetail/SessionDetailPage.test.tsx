import { readFileSync } from 'node:fs';
import { join } from 'node:path';

import { act, fireEvent, render, screen, waitFor, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import type { PulledRecord } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { memoryStore } from '../../../model/localStore';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppFrame } from '../../AppFrame';
import { AppServicesProvider } from '../../context';
import { copy } from '../../copy';

const words = copy.sessionDetail;
const named = (name: string) => seedRecords.find((r) => r.data.name === name)!;
const BENCH = named('Bench press').id;
const AT = new Date(2026, 11, 22, 7, 30).getTime();
const SESSION = 'a'.repeat(32);
const FIRST = 'b'.repeat(32);
const SECOND = 'c'.repeat(32);
const PATH = `/sessions/${SESSION}`;

const record = (id: string, kind: string, data: Record<string, unknown>, hidden = false): PulledRecord => ({
  id,
  kind,
  changed_at_ms: AT,
  approx: false,
  writer: 'w',
  hidden,
  data,
  change_no: 1000,
});
const setData = (n: number, weight_g: number, reps: number) => ({
  session_id: SESSION,
  exercise_id: BENCH,
  set_no: n,
  weight_g,
  reps,
  logged_at_ms: AT + n * 60_000,
});
const records = [
  record(SESSION, 'session', { routine_id: named('Routine A').id, variant: 1, started_at_ms: AT, day: '2026-12-22' }),
  record(FIRST, 'set', setData(1, 55_000, 8)),
  record(SECOND, 'set', setData(2, 55_000, 7)),
];

async function open(path = PATH, width = 1280, store = memoryStore(), extra: PulledRecord[] = []) {
  setTestWidth(width);
  history.replaceState(null, '', path);
  const api = fakeApi({
    changes: () =>
      Promise.resolve({ records: [...seedRecords, ...records, ...extra], next: 9999, more: false, db_id: 'd' }),
    // Never answered: what is written stays a pending write.
    writeRecords: () => new Promise(() => {}),
  });
  const replica = new Replica(api, { store });
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => AT}>
        <ReplicaProvider replica={replica}>
          <AppFrame username="alex" onLogOut={() => {}} />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { user: userEvent.setup(), pending: () => store.outbox() };
}

afterEach(() => {
  vi.unstubAllGlobals();
  history.replaceState(null, '', '/');
});

/** The page's column too narrow for the editor beside the list: at 1000 px it is a panel. */
const narrowSplit = () =>
  vi.stubGlobal(
    'ResizeObserver',
    class {
      constructor(private readonly callback: ResizeObserverCallback) {}
      observe(target: Element) {
        const width = target.hasAttribute('data-split') ? 700 : window.innerWidth;
        this.callback([{ target, contentRect: { width } } as ResizeObserverEntry], this);
      }
      unobserve() {}
      disconnect() {}
    },
  );

const button = (name: string) => screen.getByRole('button', { name });
const correctSecond = words.correct(2, 'Bench press', '55 kg × 7');
const save = () => button(copy.save);
const moreReps = () => button(copy.session.moreReps);
const reps = () => screen.getByRole('spinbutton', { name: copy.session.reps });

describe('the session detail page', () => {
  it('shows the session and its sets', async () => {
    await open();
    expect(screen.getByRole('heading', { level: 1, name: 'TUE 22 DEC' })).toBeInTheDocument();
    expect(screen.getByText('Routine A · A1')).toBeInTheDocument();
    expect(screen.getByText('07:30')).toBeInTheDocument();
    expect(screen.getByRole('heading', { level: 2, name: /Bench press/ })).toBeInTheDocument();
    expect(button(correctSecond)).toBeInTheDocument();
  });

  it('HIDE hides a set at once and UNHIDE shows it', async () => {
    const { user, pending } = await open();
    await user.click(button(words.hideSet(2, 'Bench press')));
    expect(button(words.hiddenSet(2, 'Bench press', '55 kg × 7'))).toHaveAttribute('aria-disabled', 'true');
    expect(await pending()).toMatchObject([{ id: SECOND, kind: 'set', patch: {}, hidden: true }]);
    await user.click(button(words.unhideSet(2, 'Bench press')));
    expect(button(correctSecond)).toBeInTheDocument();
    expect(await pending()).toMatchObject([{ id: SECOND, hidden: false }]);
  });

  it('wide: the selected row is marked, and SAVE writes a correction', async () => {
    const { user, pending } = await open();
    await user.click(button(correctSecond));
    expect(button(correctSecond)).toHaveAttribute('aria-current', 'true');
    expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
    expect(screen.getByText(words.loggedAt('55 kg × 7', '07:32'))).toBeInTheDocument();
    expect(save()).toBeDisabled();
    await user.click(moreReps());
    await user.click(save());
    const writes = await pending();
    expect(writes).toHaveLength(2);
    expect(writes[0]).toMatchObject({ id: SECOND, kind: 'set', patch: {}, hidden: true });
    expect(writes[1]!.patch).toMatchObject({ ...setData(2, 55_000, 8), corrects: SECOND });
    // Once, with the new values, still open and saved.
    const corrected = button(words.correct(2, 'Bench press', '55 kg × 8'));
    expect(corrected).toHaveAttribute('aria-current', 'true');
    expect(screen.queryByRole('button', { name: correctSecond })).not.toBeInTheDocument();
    expect(screen.queryByText(copy.unsaved)).not.toBeInTheDocument();
    expect(save()).toBeDisabled();
  });

  it('wide: the selected row is marked across its full width, HIDE included (walk F20)', async () => {
    const { user } = await open();
    await user.click(button(correctSecond));
    const row = button(correctSecond).closest('li')!;
    expect(row).toHaveAttribute('data-selected', 'true');
    expect(row.className).toContain('bg-(image:--sb-gradient-accent-fade)');
    // The fade is the row's, not the set button's alone.
    expect(button(correctSecond).className).not.toContain('gradient');
    // Nor a hover tint or line of its own, which would stop at HIDE; it keeps the state layer, the source of the
    // focus ring (`stateLayer.css`), for the row a keyboard just chose.
    expect(button(correctSecond)).toHaveClass('sb-state-layer');
    expect(button(correctSecond)).toHaveClass('hover:before:bg-transparent');
    expect(button(correctSecond)).not.toHaveClass('sb-state-line');
    const css = readFileSync(join(import.meta.dirname, '../../../ds/foundation/stateLayer.css'), 'utf8');
    expect(css).toMatch(/\.sb-state-layer:focus-visible[^{]*\{[^}]*outline: 2px solid/);
    expect(within(row).getByRole('button', { name: words.hideSet(2, 'Bench press') })).toBeInTheDocument();
  });

  it("a dumbbell exercise's weight reads per dumbbell, as Stats' KG EACH (walk F14)", async () => {
    const rows = named('Bent-over rows').id;
    const dumbbellSet = record('d'.repeat(32), 'set', { ...setData(3, 17_500, 12), exercise_id: rows });
    const { user } = await open(PATH, 1280, memoryStore(), [dumbbellSet]);
    const value = words.setDetailEach('17.5', 12);
    expect(value).toBe('17.5 kg each × 12');
    await user.click(button(words.correct(3, 'Bent-over rows', value)));
    expect(screen.getByText(words.loggedAt(value, '07:33'))).toBeInTheDocument();
    expect(screen.getByRole('spinbutton', { name: words.weightEach })).toBeInTheDocument();
    // A barbell's stays as it was.
    expect(button(correctSecond)).toBeInTheDocument();
  });

  it('says "Unsaved changes" until SAVE, and leaving asks', async () => {
    const { user } = await open();
    await user.click(button(correctSecond));
    expect(screen.queryByText(copy.unsaved)).not.toBeInTheDocument();
    await user.click(moreReps());
    expect(screen.getByText(copy.unsaved)).toBeInTheDocument();
    // Another row asks too.
    await user.click(button(words.correct(1, 'Bench press', '55 kg × 8')));
    let dialog = screen.getByRole('alertdialog', { name: copy.leave.title });
    await user.click(within(dialog).getByRole('button', { name: /cancel/i }));
    expect(reps()).toHaveAttribute('aria-valuenow', '8');
    // Back asks, and keeps the editor.
    await act(async () => history.back());
    dialog = await screen.findByRole('alertdialog', { name: copy.leave.title });
    await user.click(within(dialog).getByRole('button', { name: /cancel/i }));
    expect(screen.getByText(copy.unsaved)).toBeInTheDocument();
    await user.click(screen.getByRole('link', { name: copy.nav.dashboard }));
    expect(screen.getByRole('alertdialog', { name: copy.leave.title })).toBeInTheDocument();
    expect(location.pathname).toBe(PATH);
  });

  it('HIDE SESSION hides the session', async () => {
    const { user, pending } = await open();
    await user.click(button(copy.stats.hideSession('Tue 22 Dec')));
    expect(await pending()).toMatchObject([{ id: SESSION, kind: 'session', patch: {}, hidden: true }]);
    await user.click(button(copy.stats.unhideSession('Tue 22 Dec')));
    expect(await pending()).toMatchObject([{ id: SESSION, hidden: false }]);
  });

  it('HIDE and UNHIDE end on one edge; the phone chevron keeps its distance from them', async () => {
    await open(PATH, 390);
    const hide = button(words.hideSet(2, 'Bench press'));
    expect(hide).toHaveClass('justify-end', 'pe-0');
    expect(button(correctSecond)).toHaveClass('pe-sb-md');
    await userEvent.click(hide);
    expect(await screen.findByRole('button', { name: words.unhideSet(2, 'Bench press') })).toHaveClass(
      'justify-end',
      'pe-0',
    );
  });

  it('a hidden set opens no editor', async () => {
    const { user } = await open();
    await user.click(button(words.hideSet(2, 'Bench press')));
    await user.click(button(words.hiddenSet(2, 'Bench press', '55 kg × 7')));
    expect(screen.queryByRole('spinbutton')).not.toBeInTheDocument();
  });

  it("phone: a visible row's editor is a sub-view whose back reads the date", async () => {
    const { user } = await open(PATH, 390);
    expect(button(correctSecond).querySelector('[data-component="SbIcon"]')).not.toBeNull();
    await user.click(button(correctSecond));
    expect(reps()).toBeInTheDocument();
    expect(screen.queryByRole('button', { name: correctSecond })).not.toBeInTheDocument();
    await user.click(screen.getByRole('link', { name: 'TUE 22 DEC' }));
    await waitFor(() => expect(button(correctSecond)).toHaveFocus());
    expect(screen.queryByRole('spinbutton')).not.toBeInTheDocument();
  });

  it('where the editor does not fit beside the list it is a panel, closed by × through the guard', async () => {
    narrowSplit();
    const { user } = await open(PATH, 1000);
    await user.click(button(correctSecond));
    const panel = screen.getByRole('dialog', { name: 'Bench press' });
    await user.click(within(panel).getByRole('button', { name: copy.session.moreReps }));
    expect(within(panel).getByText(copy.unsaved)).toBeInTheDocument();
    await user.click(within(panel).getByRole('button', { name: 'Close' }));
    await user.click(within(screen.getByRole('alertdialog', { name: copy.leave.title })).getByRole('button', { name: copy.leave.leave }));
    await waitFor(() => expect(screen.queryByRole('dialog')).not.toBeInTheDocument());
    expect(button(correctSecond)).toHaveFocus();
  });

  it("phone: the sub-view's back asks before it drops unsaved changes", async () => {
    const { user } = await open(PATH, 390);
    await user.click(button(correctSecond));
    await user.click(moreReps());
    await user.click(screen.getByRole('link', { name: 'TUE 22 DEC' }));
    const dialog = screen.getByRole('alertdialog', { name: copy.leave.title });
    await user.click(within(dialog).getByRole('button', { name: /cancel/i }));
    expect(reps()).toHaveAttribute('aria-valuenow', '8');
    await user.click(screen.getByRole('link', { name: 'TUE 22 DEC' }));
    const again = screen.getByRole('alertdialog', { name: copy.leave.title });
    await user.click(within(again).getByRole('button', { name: copy.leave.leave }));
    await waitFor(() => expect(button(correctSecond)).toHaveFocus());
    expect(screen.queryByRole('spinbutton')).not.toBeInTheDocument();
  });

  it.each([
    ['Escape', (panel: HTMLElement) => fireEvent.keyDown(panel, { key: 'Escape' })],
    [
      'the scrim',
      (panel: HTMLElement) => {
        fireEvent.pointerDown(panel);
        fireEvent.click(panel);
      },
    ],
  ])('the panel asks before %s drops unsaved changes', async (_, dismiss) => {
    narrowSplit();
    const { user } = await open(PATH, 1000);
    await user.click(button(correctSecond));
    const panel = screen.getByRole('dialog', { name: 'Bench press' });
    await user.click(within(panel).getByRole('button', { name: copy.session.moreReps }));
    act(() => void dismiss(panel));
    const dialog = screen.getByRole('alertdialog', { name: copy.leave.title });
    await user.click(within(dialog).getByRole('button', { name: /cancel/i }));
    expect(within(panel).getByText(copy.unsaved)).toBeInTheDocument();
    act(() => void dismiss(panel));
    await user.click(
      within(screen.getByRole('alertdialog', { name: copy.leave.title })).getByRole('button', { name: copy.leave.leave }),
    );
    await waitFor(() => expect(screen.queryByRole('dialog')).not.toBeInTheDocument());
  });

  it('a session that waits only in the outbox is not "not found" while the outbox is read, then shows', async () => {
    const store = memoryStore();
    const only = 'd'.repeat(32);
    await store.mergePending(
      [{ id: only, kind: 'session', patch: { routine_id: null, started_at_ms: AT, day: '2026-12-22' } }],
      AT,
    );
    const read = store.outbox.bind(store);
    let release = () => {};
    const held = new Promise<void>((resolve) => (release = resolve));
    vi.spyOn(store, 'outbox').mockImplementation(() => held.then(read));
    await open(`/sessions/${only}`, 1280, store);
    expect(screen.queryByRole('heading', { level: 1 })).not.toBeInTheDocument();
    await act(async () => release());
    expect(await screen.findByRole('heading', { level: 1, name: 'TUE 22 DEC' })).toBeInTheDocument();
  });

  it("the Stats log's date opens the page", async () => {
    const { user } = await open('/stats');
    await user.click(screen.getByRole('link', { name: 'Tue 22 Dec' }));
    expect(location.pathname).toBe(PATH);
    expect(screen.getByRole('heading', { level: 1, name: 'TUE 22 DEC' })).toBeInTheDocument();
  });

  it('an unknown id shows the not-found page', async () => {
    await open('/sessions/nothing');
    expect(screen.getByRole('heading', { level: 1, name: copy.notFound })).toBeInTheDocument();
  });
});
