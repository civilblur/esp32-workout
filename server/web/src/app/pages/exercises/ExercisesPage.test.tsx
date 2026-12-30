import { act, render, screen, waitFor, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { fakeServer } from '../../../../test/fakeServer';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import { ApiError, type ApiClient } from '../../../api/client';
import { SbProvider } from '../../../ds';
import { utf8Length } from '../../../model/records';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppFrame } from '../../AppFrame';
import { AppServicesProvider } from '../../context';
import { copy } from '../../copy';
import { pick } from '../../../../test/select';

const words = copy.exercises;
const idOf = (name: string) => seedRecords.find((r) => r.kind === 'exercise' && r.data.name === name)!.id;

async function open(path: string, width = 1280, overrides: Partial<ApiClient> = {}) {
  setTestWidth(width);
  history.replaceState(null, '', path);
  const backend = fakeServer();
  const api = fakeApi({ changes: backend.changes, writeRecords: backend.writeRecords, ...overrides });
  const replica = new Replica(api);
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => 0}>
        <ReplicaProvider replica={replica}>
          <AppFrame username="alex" onLogOut={() => {}} />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { user: userEvent.setup(), api, replica, backend };
}

afterEach(() => history.replaceState(null, '', '/'));

const nameField = () => screen.getByRole('textbox', { name: words.name });
const save = () => screen.getByRole('button', { name: /^Save / });
const rows = () => within(screen.getByRole('list', { name: words.list })).getAllByRole('link');
const row = (name: string) => rows().find((r) => r.getAttribute('aria-label')!.startsWith(`${name},`))!;
const written = (api: ApiClient) => vi.mocked(api.writeRecords).mock.calls.map(([writes]) => writes);

test('wide lists the exercises beside the first one', async () => {
  await open('/exercises');
  expect(location.pathname).toBe(`/exercises/${idOf('Bench press')}`);
  expect(rows()).toHaveLength(15);
  expect(screen.getByText(words.count(15))).toBeInTheDocument();
  expect(row('Bench press')).toHaveAttribute('aria-current', 'true');
  expect(row('Shoulder press')).toHaveAccessibleName('Shoulder press, Shoulders, used in Routine B');
  expect(row('Shoulder press')).toHaveTextContent('Shoulders + triceps');
  expect(row('Biceps curls')).toHaveTextContent('Routine A (A1), Routine B (B1)');
  expect(row('Biceps curls')).toHaveTextContent('Dumbbell');
  expect(nameField()).toHaveValue('Bench press');
  expect(save()).toBeDisabled();
});

test('search filters by name', async () => {
  const { user } = await open('/exercises');
  await user.type(screen.getByRole('searchbox', { name: words.search }), 'PRESS');
  expect(rows().map((r) => r.getAttribute('aria-label')!.split(',')[0])).toEqual([
    'Bench press',
    'Decline press',
    'Shoulder press',
  ]);
  // The search stays while another row is opened.
  await user.click(row('Shoulder press'));
  expect(nameField()).toHaveValue('Shoulder press');
  expect(rows()).toHaveLength(3);
});

test('editing and saving writes one record with its base', async () => {
  const { user, api, replica } = await open(`/exercises/${idOf('Shoulder press')}`);
  const before = replica.snapshot().exercises.find((e) => e.name === 'Shoulder press')!;
  await user.clear(nameField());
  await user.type(nameField(), 'Overhead press ');
  expect(screen.getByRole('status')).toHaveTextContent(copy.unsaved);
  await user.click(save());
  expect(written(api)).toEqual([
    [
      expect.objectContaining({
        id: before.id,
        kind: 'exercise',
        hidden: false,
        base_change_no: before.changeNo,
        data: expect.objectContaining({ name: 'Overhead press', picture: 'shoulder-press' }),
      }),
    ],
  ]);
  expect(screen.getByRole('status')).toBeEmptyDOMElement();
  expect(nameField()).toHaveValue('Overhead press');
  expect(save()).toBeDisabled();
});

test('a name is cleaned before it is trimmed: a zero-width space after a space goes with it', async () => {
  const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`);
  await user.clear(nameField());
  await user.type(nameField(), 'Bench \u200B');
  await user.click(save());
  expect(written(api)).toEqual([[expect.objectContaining({ data: expect.objectContaining({ name: 'Bench' }) })]]);
  // Only invisible characters: an empty name, refused here with the empty-name message, nothing sent.
  await user.clear(nameField());
  await user.type(nameField(), '\u200B\uFEFF');
  await user.click(save());
  expect(written(api)).toHaveLength(1);
  expect(nameField()).toHaveAccessibleDescription(copy.exercises.nameError);
});

/** What the test writes and reads as the element's scroll offset (jsdom lays nothing out). */
function scrollOf(element: HTMLElement) {
  let top = 0;
  const writes: number[] = [];
  Object.defineProperty(element, 'scrollTop', {
    get: () => top,
    set: (value: number) => {
      top = value;
      writes.push(value);
    },
  });
  return { set: (value: number) => (top = value), get: () => top, writes };
}

test('wide side by side, the page holds still and the list and the editor scroll on their own', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`);
  const page = document.querySelector('[data-component="SbPage"]')!;
  expect(page).toHaveAttribute('data-height', 'full');
  const panes = [...document.querySelectorAll<HTMLElement>('[data-pane]')];
  expect(panes.map((pane) => [pane.dataset.pane, pane.dataset.component])).toEqual([
    ['start', 'SbScroll'],
    ['end', 'SbScroll'],
  ]);
  expect(panes[0]).toContainElement(screen.getByRole('list', { name: words.list }));
  expect(panes[1]).toContainElement(nameField());
  // The list's head (the count, search, NEW) stays at its pane's top.
  expect(screen.getByText(words.count(15)).closest('[data-component="SbCard"]')).toHaveAttribute('data-sticky', 'true');
  const list = scrollOf(panes[0]!);
  const editor = scrollOf(panes[1]!);
  list.set(900);
  editor.set(400);
  await user.click(row('Biceps curls'));
  expect(nameField()).toHaveValue('Biceps curls');
  // The list stays where it was; the newly picked exercise starts at its top.
  expect(list.get()).toBe(900);
  expect(list.writes).toEqual([]);
  expect(editor.get()).toBe(0);
});

test.each([960, 390])('at %i px there are no panes: the page scrolls as before', async (width) => {
  await open(`/exercises/${idOf('Shoulder press')}`, width);
  expect(document.querySelector('[data-pane]')).toBeNull();
  expect(document.querySelector('[data-component="SbPage"]')).toHaveAttribute('data-height', 'auto');
});

/** The group a body map in `element` paints solid. */
const solidGroups = (element: Element) =>
  [...element.querySelectorAll('path[data-region]')]
    .filter((path) => (path as SVGPathElement).style.fill !== 'none')
    .map((path) => path.getAttribute('data-region'));

test("PRIMARY's options and SECONDARY's chips show their group on the body map, EQUIPMENT's options their icon", async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`);
  const primary = screen.getByRole('combobox', { name: words.primary });
  expect(solidGroups(primary)).toEqual(['shoulders']);
  await user.click(primary);
  const option = screen.getByRole('option', { name: 'Hamstrings' });
  expect(option.querySelector('svg')).toHaveAttribute('width', '32');
  expect(solidGroups(option)).toEqual(['hamstrings']);
  // Read out by its name only: the figure is decoration there.
  expect(option).toHaveAccessibleName('Hamstrings');
  await user.keyboard('{Escape}');
  const chip = screen.getByRole('button', { name: 'Chest' });
  expect(chip.querySelector('svg')).toHaveAttribute('width', '24');
  expect(solidGroups(chip)).toEqual(['chest']);
  await user.click(screen.getByRole('combobox', { name: words.equipment }));
  const paths = screen.getAllByRole('option').map((each) => each.querySelector('[data-component="SbIcon"] path')?.getAttribute('d'));
  expect(new Set(paths).size).toBe(4);
  expect(paths.every(Boolean)).toBe(true);
  // The list's EQUIPMENT column too.
  expect(row('Shoulder press').querySelector('[data-component="SbIcon"]')).not.toBeNull();
});

test("on a phone PRIMARY's sheet draws its figures bigger, for its bigger rows", async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 390);
  await user.click(screen.getByRole('combobox', { name: words.primary }));
  const sheet = screen.getByRole('dialog', { name: words.primary });
  expect(within(sheet).getByRole('option', { name: 'Chest' }).querySelector('svg')).toHaveAttribute('width', '40');
});

test('the form edits groups, equipment, rest and note', async () => {
  const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`);
  const chips = () => within(screen.getByRole('group', { name: words.secondary })).getAllByRole('button');
  expect(chips()).toHaveLength(11);
  expect(chips().map((c) => c.textContent)).not.toContain('Shoulders');
  await pick(user, screen.getByRole('combobox', { name: words.primary }), 'Triceps');
  // The primary group leaves the secondary ones.
  expect(chips().map((c) => c.textContent)).not.toContain('Triceps');
  await user.click(screen.getByRole('button', { name: 'Chest' }));
  await pick(user, screen.getByRole('combobox', { name: words.equipment }), 'Barbell');
  expect(screen.getByRole('spinbutton', { name: words.rest })).toHaveTextContent('1:30');
  await user.click(screen.getByRole('button', { name: words.restLonger }));
  await user.type(screen.getByRole('textbox', { name: words.note }), 'Slow');
  await user.click(save());
  expect(written(api)[0]![0]!.data).toMatchObject({
    primary: 'triceps',
    secondary: ['chest'],
    equipment: 'barbell',
    dumbbells: 1,
    handle_id: null,
    rest_s: 105,
    note: 'Slow',
  });
});

test('DEFAULT REST says the routines keep their own rest (design "Rest timer")', async () => {
  await open(`/exercises/${idOf('Shoulder press')}`);
  expect(screen.getByRole('group', { name: words.rest })).toHaveAccessibleDescription(words.restHelp);
});

test('NOTE comes before STEPS, and the steps are edited and saved as written', async () => {
  const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`);
  const note = screen.getByRole('textbox', { name: words.note });
  const steps = screen.getByRole('textbox', { name: words.steps });
  expect(note.compareDocumentPosition(steps) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  expect(note).toHaveAttribute('placeholder', words.notePlaceholder);
  expect(steps).toHaveAccessibleDescription(words.stepsHelp(utf8Length((steps as HTMLTextAreaElement).value), 600));
  // The seeded exercise comes with its steps, one per line.
  expect((steps as HTMLTextAreaElement).value).toMatch(/^1\. .*\n2\. /);
  await user.clear(steps);
  await user.type(steps, '1. Up.{Enter}2. Down.');
  await user.click(save());
  expect(written(api)[0]![0]!.data).toMatchObject({ how: '1. Up.\n2. Down.', note: '' });
});

test('under STEPS, the part of the limit used, counted as the server counts it', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`);
  const steps = screen.getByRole('textbox', { name: words.steps });
  await user.clear(steps);
  expect(steps).toHaveAccessibleDescription(words.stepsHelp(0, 600));
  await user.type(steps, '1. Lyft ändå');
  // ä and å are two bytes each.
  expect(steps).toHaveAccessibleDescription(words.stepsHelp(14, 600));
});

test('under STEPS, what the board cannot draw, without blocking SAVE', async () => {
  const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`);
  const steps = screen.getByRole('textbox', { name: words.steps });
  await user.clear(steps);
  await user.type(steps, '1. Lyft ändå 💪 漢');
  const used = utf8Length('1. Lyft ändå 💪 漢');
  expect(steps).toHaveAccessibleDescription(`${words.stepsHelp(used, 600)}. ${words.stepsUnseen('💪 漢')}`);
  await user.click(save());
  expect(written(api)[0]![0]!.data).toMatchObject({ how: '1. Lyft ändå 💪 漢' });
});

test('steps over 600 bytes are said under their field, and nothing is written', async () => {
  const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`);
  const steps = () => screen.getByRole('textbox', { name: words.steps });
  await user.clear(steps());
  await user.click(steps());
  await user.paste('x'.repeat(601));
  await user.click(save());
  expect(steps()).toHaveAccessibleDescription(`${words.stepsHelp(601, 600)} ${words.stepsError(600)}`);
  expect(api.writeRecords).not.toHaveBeenCalled();
});

test('save_stale_keeps_the_draft', async () => {
  const writeRecords = vi.fn<ApiClient['writeRecords']>();
  const { user, backend } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { writeRecords });
  const id = idOf('Shoulder press');
  writeRecords.mockImplementationOnce(() => {
    backend.change(id, { rest_s: 30, from_device: 7 });
    return Promise.reject(new ApiError(409, 'stale', '', 0));
  });
  writeRecords.mockImplementation(backend.writeRecords);
  await user.clear(nameField());
  await user.type(nameField(), 'Overhead press');
  await user.click(save());
  expect(screen.getByRole('alert')).toHaveTextContent(copy.stale);
  expect(nameField()).toHaveValue('Overhead press');
  await user.click(save());
  const [[second]] = writeRecords.mock.calls[1]!;
  expect(second).toMatchObject({
    base_change_no: seedRecords.length + 1,
    // The later change wins; the other writer's unknown key stays.
    data: { name: 'Overhead press', rest_s: 90, from_device: 7 },
  });
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

test('a save with the server gone says it will save when back online and keeps the draft (F08)', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, {
    writeRecords: () => Promise.reject(new ApiError(0, 'offline', 'no answer')),
  });
  await user.type(nameField(), '!');
  await user.click(save());
  expect(screen.getByText(copy.saveOffline)).toBeInTheDocument();
  expect(nameField()).toHaveValue('Shoulder press!');
});

test('a save that fails says so and keeps the draft', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, {
    writeRecords: () => Promise.reject(new ApiError(422, 'invalid_record', '', 0)),
  });
  await user.type(nameField(), '!');
  await user.click(save());
  expect(screen.getByRole('alert')).toHaveTextContent(copy.saveFailed);
  expect(nameField()).toHaveValue('Shoulder press!');
  expect(save()).toBeEnabled();
});

test('a change from the device shows while nothing is edited', async () => {
  const { replica, backend } = await open(`/exercises/${idOf('Shoulder press')}`);
  backend.change(idOf('Shoulder press'), { note: 'From the device' });
  await act(() => replica.refresh());
  expect(screen.getByRole('textbox', { name: words.note })).toHaveValue('From the device');
});

test('a new exercise needs a name and a group, then opens as stored', async () => {
  const { user, api } = await open('/exercises');
  await user.click(screen.getByRole('button', { name: words.newExercise }));
  expect(location.pathname).toBe('/exercises/new');
  expect(screen.getByRole('status')).toHaveTextContent(words.newStatus);
  expect(screen.queryByRole('button', { name: words.delete })).not.toBeInTheDocument();
  expect(screen.getByText(words.noPicture)).toBeInTheDocument();
  await user.click(screen.getByRole('button', { name: words.saveNewLabel }));
  expect(screen.getByText(words.nameError)).toBeInTheDocument();
  expect(screen.getByText(words.primaryError)).toBeInTheDocument();
  expect(api.writeRecords).not.toHaveBeenCalled();
  await user.type(nameField(), "Farmer's walk");
  await pick(user, screen.getByRole('combobox', { name: words.primary }), 'Forearms');
  await user.click(screen.getByRole('button', { name: words.saveNewLabel }));
  const write = written(api)[0]![0];
  expect(write).toMatchObject({ kind: 'exercise', base_change_no: 0, data: { name: "Farmer's walk", dumbbells: 2 } });
  expect(location.pathname).toBe(`/exercises/${write!.id}`);
  expect(nameField()).toHaveValue("Farmer's walk");
  expect(rows()).toHaveLength(16);
  expect(row("Farmer's walk")).toHaveTextContent(words.notInRoutine);
});

test('leaving with changes asks first', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`);
  await user.type(nameField(), '!');
  await user.click(row('Bench press'));
  const dialog = screen.getByRole('alertdialog', { name: copy.leave.title });
  await user.click(within(dialog).getByRole('button', { name: copy.leave.leave }));
  expect(nameField()).toHaveValue('Bench press');
  await user.click(row('Shoulder press'));
  expect(nameField()).toHaveValue('Shoulder press');
});

test('delete asks first and names the routines', async () => {
  const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`);
  await user.click(screen.getByRole('button', { name: 'Delete shoulder press' }));
  const dialog = screen.getByRole('alertdialog', { name: 'Delete shoulder press?' });
  expect(dialog).toHaveTextContent('It leaves Routine B. The sets you logged with it stay in your history.');
  expect(api.writeRecords).not.toHaveBeenCalled();
  await user.click(within(dialog).getByRole('button', { name: words.deleteConfirm }));
  expect(written(api)).toHaveLength(1);
  expect(written(api)[0]!.map((w) => [w.kind, w.hidden])).toEqual([
    ['exercise', true],
    ['routine', false],
  ]);
  expect(screen.queryByRole('alertdialog')).not.toBeInTheDocument();
  expect(rows()).toHaveLength(14);
  expect(nameField()).toHaveValue('Bench press');
});

test('a delete that fails says so', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, {
    writeRecords: () => Promise.reject(new ApiError(409, 'stale', '', 0)),
  });
  await user.click(screen.getByRole('button', { name: 'Delete shoulder press' }));
  await user.click(screen.getByRole('button', { name: words.deleteConfirm }));
  expect(screen.queryByRole('alertdialog')).not.toBeInTheDocument();
  expect(screen.getByRole('alert')).toHaveTextContent(words.deleteFailed);
  expect(rows()).toHaveLength(15);
});

test('the phone has a list page and an editor page', async () => {
  const { user } = await open('/exercises', 390);
  expect(location.pathname).toBe('/exercises');
  expect(screen.queryByRole('textbox', { name: words.name })).not.toBeInTheDocument();
  expect(screen.getByRole('button', { name: words.newExercise })).toHaveTextContent(words.newShort);
  expect(document.querySelector('[data-component="SbPage"] > [data-part="body"]')).toHaveClass('px-0');
  expect(row('Bench press')).toHaveAttribute('data-size', 'md');
  expect(row('Bench press')).toHaveAttribute('data-truncate');
  await user.click(row('Shoulder press'));
  expect(location.pathname).toBe(`/exercises/${idOf('Shoulder press')}`);
  expect(screen.queryByRole('list', { name: words.list })).not.toBeInTheDocument();
  expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent('Shoulder press');
  expect(document.querySelector('[data-component="SbStepper"]')).toHaveAttribute('data-size', 'lg');
  // The bar's link; the EXERCISES tab has the same name.
  await user.click(within(screen.getByRole('banner')).getByRole('link', { name: words.back }));
  expect(location.pathname).toBe('/exercises');
  await user.click(screen.getByRole('button', { name: words.newExercise }));
  expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent(words.newExercise);
});

test('an address without an exercise goes to the list', async () => {
  await open(`/exercises/${'0'.repeat(32)}`, 390);
  expect(location.pathname).toBe('/exercises');
});

test("an exercise without a picture draws its muscles, named by its groups", async () => {
  const { user } = await open('/exercises/new');
  await pick(user, screen.getByRole('combobox', { name: words.primary }), 'Forearms');
  expect(within(screen.getByRole('group', { name: words.picture })).getByRole('img')).toHaveAccessibleName(
    copy.trains('Forearms'),
  );
});

test('where the list and its editor do not fit side by side, the editor is a panel over the list, opened from a row', async () => {
  // Wide, but the column (jsdom reports the window's width for it too) is under what the two need side by side.
  const { user } = await open('/exercises', 950);
  // Nothing opens by itself.
  expect(location.pathname).toBe('/exercises');
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(screen.queryByRole('textbox', { name: words.name })).toBeNull();

  await user.click(row('Shoulder press'));
  expect(location.pathname).toBe(`/exercises/${idOf('Shoulder press')}`);
  const panel = screen.getByRole('dialog', { name: 'Shoulder press' });
  expect(within(panel).getByRole('textbox', { name: words.name })).toHaveValue('Shoulder press');
  // SAVE is in the panel's foot, the page's header has none.
  expect(within(panel).getByRole('button', { name: /^Save / })).toBeDisabled();
  expect(screen.getAllByRole('button', { name: /^Save / })).toHaveLength(1);
  await user.type(within(panel).getByRole('textbox', { name: words.name }), 's');
  expect(within(panel).getByRole('status')).toHaveTextContent(copy.unsaved);

  // × asks first: there are unsaved changes (the Back it takes is undone while it asks).
  await user.click(within(panel).getByRole('button', { name: 'Close' }));
  const asking = await screen.findByRole('alertdialog', { name: copy.leave.title });
  await waitFor(() => expect(location.pathname).toBe(`/exercises/${idOf('Shoulder press')}`));
  // CANCEL keeps the panel and its draft.
  await user.click(within(asking).getByRole('button', { name: 'CANCEL' }));
  expect(within(screen.getByRole('dialog', { name: 'Shoulder press' })).getByRole('textbox', { name: words.name })).toHaveValue(
    'Shoulder presss',
  );
});

test("the panel's × goes back to the list it was opened from, so Back after it does not open the panel again", async () => {
  const { user } = await open('/exercises', 950);
  const before = (history.state as { idx?: number } | null)?.idx ?? 0;
  await user.click(row('Shoulder press'));
  expect(location.pathname).toBe(`/exercises/${idOf('Shoulder press')}`);
  await user.click(within(screen.getByRole('dialog', { name: 'Shoulder press' })).getByRole('button', { name: 'Close' }));
  await waitFor(() => expect(location.pathname).toBe('/exercises'));
  // The list's own entry, not a new one after the panel's.
  expect((history.state as { idx?: number } | null)?.idx ?? 0).toBe(before);
  expect(screen.queryByRole('dialog')).toBeNull();
});

test('narrowed from side by side to a panel: unsaved changes stay open in the panel, a clean editor closes', async () => {
  const { user } = await open(`/exercises/${idOf('Shoulder press')}`);
  expect(screen.queryByRole('dialog')).toBeNull();
  await user.type(nameField(), 's');
  setTestWidth(950);
  const panel = screen.getByRole('dialog', { name: 'Shoulder press' });
  expect(within(panel).getByRole('textbox', { name: words.name })).toHaveValue('Shoulder presss');
  // Back to side by side: the same draft beside the list.
  setTestWidth(1280);
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(nameField()).toHaveValue('Shoulder presss');
});

test('narrowed from side by side to a panel with nothing unsaved, the list stays alone', async () => {
  await open(`/exercises/${idOf('Shoulder press')}`);
  setTestWidth(950);
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(location.pathname).toBe('/exercises');
});

describe('the picture', () => {
  const ID = '0123456789abcdef0123456789abcdef';
  let side = 600;

  beforeEach(() => {
    side = 600;
    vi.stubGlobal('createImageBitmap', async () => ({ width: side, height: side, close: () => {} }));
    const context = { fillRect: () => {}, drawImage: () => {} };
    vi.spyOn(HTMLCanvasElement.prototype, 'getContext').mockReturnValue(context as never);
    vi.spyOn(HTMLCanvasElement.prototype, 'toBlob').mockImplementation((done) =>
      done(new Blob(['jpeg'], { type: 'image/jpeg' })),
    );
  });
  afterEach(() => {
    vi.unstubAllGlobals();
    vi.restoreAllMocks();
  });

  const picture = () => within(screen.getByRole('group', { name: words.picture }));
  const fileInput = () => document.querySelector<HTMLInputElement>('input[type="file"]')!;
  const photo = () => new File(['photo'], 'photo.png', { type: 'image/png' });
  const uploaded = () => vi.fn(async () => ({ picture_id: ID }));

  test('CHOOSE PICTURE uploads and shows it as the draft’s', async () => {
    const uploadPicture = uploaded();
    const { user, api } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture });
    expect(picture().getByText(words.builtIn)).toBeInTheDocument();
    expect(picture().queryByText(words.pictureBoard)).toBeNull();
    const choose = picture().getByRole('button', { name: words.choosePicture });
    expect(choose).toHaveAccessibleDescription(words.pictureHelp);
    expect(fileInput()).toHaveAttribute('accept', 'image/*');

    await user.upload(fileInput(), photo());
    expect(uploadPicture).toHaveBeenCalledOnce();
    expect(await picture().findByText(words.pictureNew)).toBeInTheDocument();
    expect(picture().getByRole('img', { name: words.uploadedLabel('Shoulder press') })).toHaveAttribute(
      'src',
      `/api/v1/pictures/${ID}`,
    );
    expect(picture().getByText(words.pictureBoard)).toBeInTheDocument();
    expect(written(api)).toEqual([]);

    await user.click(save());
    expect(written(api)[0]![0]!.data).toMatchObject({ picture: 'shoulder-press', picture_upload: ID });
    expect(await picture().findByText(words.pictureUploaded)).toBeInTheDocument();
  });

  test('what is typed while the upload is out stays', async () => {
    let answer: (reply: { picture_id: string }) => void = () => {};
    const uploadPicture = vi.fn(() => new Promise<{ picture_id: string }>((resolve) => (answer = resolve)));
    const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture });
    await user.upload(fileInput(), photo());
    await user.type(nameField(), ' two');
    await act(async () => answer({ picture_id: ID }));
    expect(nameField()).toHaveValue('Shoulder press two');
    expect(picture().getByText(words.pictureNew)).toBeInTheDocument();
  });

  test('an upload for one exercise does not land on another', async () => {
    let answer: (reply: { picture_id: string }) => void = () => {};
    const uploadPicture = vi.fn(() => new Promise<{ picture_id: string }>((resolve) => (answer = resolve)));
    const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture });
    await user.upload(fileInput(), photo());
    await user.click(row('Bench press'));
    await act(async () => answer({ picture_id: ID }));
    expect(picture().getByText(words.builtIn)).toBeInTheDocument();
    expect(save()).toBeDisabled();
  });

  test('a change of the picture status is announced', async () => {
    await open(`/exercises/${idOf('Shoulder press')}`);
    expect(picture().getByText(words.builtIn).closest('[aria-live]')).toHaveAttribute('aria-live', 'polite');
  });

  test('USE BUILT-IN goes back to the built-in picture', async () => {
    const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture: uploaded() });
    await user.upload(fileInput(), photo());
    await user.click(await picture().findByRole('button', { name: words.useBuiltIn }));
    expect(picture().getByText(words.builtIn)).toBeInTheDocument();
    expect(picture().queryByRole('button', { name: words.useBuiltIn })).toBeNull();
    expect(picture().queryByText(words.pictureBoard)).toBeNull();
    expect(save()).toBeDisabled();
  });

  test('an exercise without one says REMOVE PICTURE', async () => {
    const { user } = await open('/exercises/new', 1280, { uploadPicture: uploaded() });
    expect(picture().getByText(words.noPicture)).toBeInTheDocument();
    await user.upload(fileInput(), photo());
    await user.click(await picture().findByRole('button', { name: words.removePicture }));
    expect(picture().getByText(words.noPicture)).toBeInTheDocument();
  });

  test('an unreadable picture says so', async () => {
    vi.stubGlobal('createImageBitmap', async () => Promise.reject(new Error('no')));
    const uploadPicture = uploaded();
    const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture });
    await user.upload(fileInput(), photo());
    expect(await picture().findByRole('alert')).toHaveTextContent(words.pictureErrors.unreadable);
    expect(uploadPicture).not.toHaveBeenCalled();
  });

  test('a small or a large picture says so', async () => {
    const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture: uploaded() });
    side = 100;
    await user.upload(fileInput(), photo());
    expect(await picture().findByRole('alert')).toHaveTextContent(words.pictureErrors.too_small);

    const large = photo();
    Object.defineProperty(large, 'size', { value: 20 * 1024 * 1024 + 1 });
    await user.upload(fileInput(), large);
    expect(await picture().findByText(words.pictureErrors.too_large)).toBeInTheDocument();
  });

  test('a failed upload says so, and the next try clears it', async () => {
    const uploadPicture = vi.fn(async () => ({ picture_id: ID }));
    uploadPicture.mockRejectedValueOnce(new ApiError(507, 'pictures_full', 'full'));
    const { user } = await open(`/exercises/${idOf('Shoulder press')}`, 1280, { uploadPicture });
    await user.upload(fileInput(), photo());
    expect(await picture().findByRole('alert')).toHaveTextContent(words.pictureErrors.failed);
    expect(save()).toBeDisabled();
    await user.upload(fileInput(), photo());
    expect(await picture().findByText(words.pictureNew)).toBeInTheDocument();
    expect(picture().queryByRole('alert')).toBeNull();
  });
});
