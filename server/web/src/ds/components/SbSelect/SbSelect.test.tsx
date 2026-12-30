import { fireEvent, render, screen, waitFor, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { useState } from 'react';

import { readFileSync } from 'node:fs';
import { join } from 'node:path';

import { setTestWidth } from '../../../../test/setup';
import { SbWidthProvider } from '../../foundation/width';
import { SbField, type SbOptionItem } from '../SbField';
import { placePopover, POPOVER_MAX_PX } from './place';
import { SbSelect, type SbSelectOneProps } from './SbSelect';

const groups: SbOptionItem[] = [
  { value: 'chest', label: 'Chest', start: <span data-testid="icon-chest" /> },
  { value: 'back', label: 'Back' },
  { value: 'biceps', label: 'Biceps', disabled: true },
  { value: 'triceps', label: 'Triceps' },
  { value: 'traps', label: 'Traps' },
];

function Held({ onValueChange = () => {}, name }: { onValueChange?: (value: string) => void; name?: string }) {
  const [value, setValue] = useState('back');
  return (
    <SbWidthProvider>
      <SbField label="PRIMARY" description="The main group">
        <SbSelect
          value={value}
          name={name}
          options={groups}
          onValueChange={(next) => {
            onValueChange(next);
            setValue(next);
          }}
        />
      </SbField>
      <button type="button">After</button>
    </SbWidthProvider>
  );
}

const field = () => screen.getByRole('combobox', { name: 'PRIMARY' });
const list = () => screen.getByRole('listbox', { name: 'PRIMARY' });
const active = () => list().getAttribute('aria-activedescendant');
const option = (name: string) => screen.getByRole('option', { name });

test('a combobox named by its field, showing the chosen option', () => {
  render(<Held />);
  expect(field()).toHaveTextContent('Back');
  expect(field()).toHaveAttribute('aria-haspopup', 'listbox');
  expect(field()).toHaveAttribute('aria-expanded', 'false');
  expect(field()).toHaveAccessibleDescription('The main group');
  expect(field()).toHaveAttribute('data-part', 'control');
  expect(screen.queryByRole('listbox')).toBeNull();
});

test('a click opens the list at the chosen option, the focus in it; a click on another picks it and closes', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  await user.click(field());
  expect(field()).toHaveAttribute('aria-expanded', 'true');
  expect(field()).toHaveAttribute('aria-controls', list().id);
  expect(list()).toHaveFocus();
  expect(active()).toBe(option('Back').id);
  expect(option('Back')).toHaveAttribute('aria-selected', 'true');
  expect(option('Chest')).toHaveAttribute('aria-selected', 'false');
  expect(option('Biceps')).toHaveAttribute('aria-disabled', 'true');
  await user.click(option('Triceps'));
  expect(onValueChange).toHaveBeenCalledWith('triceps');
  expect(screen.queryByRole('listbox')).toBeNull();
  expect(field()).toHaveTextContent('Triceps');
  expect(field()).toHaveFocus();
});

test('an unavailable option takes no click', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  await user.click(field());
  await user.click(option('Biceps'));
  expect(onValueChange).not.toHaveBeenCalled();
  expect(list()).toBeInTheDocument();
});

test('the keyboard: arrows past an unavailable option, Home and End, Enter picks', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  field().focus();
  await user.keyboard('{ArrowDown}');
  expect(list()).toHaveFocus();
  expect(active()).toBe(option('Back').id);
  await user.keyboard('{ArrowDown}');
  expect(active()).toBe(option('Triceps').id);
  await user.keyboard('{ArrowUp}');
  expect(active()).toBe(option('Back').id);
  await user.keyboard('{End}');
  expect(active()).toBe(option('Traps').id);
  await user.keyboard('{ArrowDown}');
  expect(active()).toBe(option('Traps').id);
  await user.keyboard('{Home}');
  expect(active()).toBe(option('Chest').id);
  await user.keyboard('{Enter}');
  expect(onValueChange).toHaveBeenCalledWith('chest');
  expect(field()).toHaveFocus();
  expect(screen.queryByRole('listbox')).toBeNull();
});

test('Space picks too; ArrowUp, Enter and Space on the field open it', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  field().focus();
  for (const key of ['{ArrowUp}', '{Enter}', ' ']) {
    await user.keyboard(key);
    expect(list()).toHaveFocus();
    await user.keyboard('{Escape}');
    expect(screen.queryByRole('listbox')).toBeNull();
  }
  await user.keyboard('{ArrowDown}{ArrowDown} ');
  expect(onValueChange).toHaveBeenCalledWith('triceps');
});

test('typing goes to the option its letters start', async () => {
  const user = userEvent.setup();
  render(<Held />);
  await user.click(field());
  await user.keyboard('t');
  expect(active()).toBe(option('Triceps').id);
  await user.keyboard('ra');
  expect(active()).toBe(option('Traps').id);
  // The same letter again, after a pause: the next option with it.
  await new Promise((resolve) => setTimeout(resolve, 600));
  await user.keyboard('t');
  expect(active()).toBe(option('Triceps').id);
});

test('typing on the closed field opens it there', async () => {
  const user = userEvent.setup();
  render(<Held />);
  field().focus();
  await user.keyboard('c');
  expect(active()).toBe(option('Chest').id);
});

test('Escape and a press outside close it without a change, the focus back on the field', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  await user.click(field());
  await user.keyboard('{ArrowDown}{Escape}');
  expect(screen.queryByRole('listbox')).toBeNull();
  expect(field()).toHaveFocus();
  await user.click(field());
  // A press on nothing focusable: the browser drops the focus to the page at its mousedown; it comes back to the field.
  await user.click(document.body);
  expect(screen.queryByRole('listbox')).toBeNull();
  await waitFor(() => expect(field()).toHaveFocus());
  expect(onValueChange).not.toHaveBeenCalled();
});

test('a press on another control closes it and leaves the focus to that control', async () => {
  const user = userEvent.setup();
  render(<Held />);
  await user.click(field());
  await user.click(screen.getByRole('button', { name: 'After' }));
  expect(screen.queryByRole('listbox')).toBeNull();
  await new Promise((resolve) => setTimeout(resolve, 10));
  expect(screen.getByRole('button', { name: 'After' })).toHaveFocus();
});

test('while typing, a space is part of the word, not a pick', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(
    <SbWidthProvider>
      <SbField label="HANDLE">
        <SbSelect
          value="a"
          options={[
            { value: 'a', label: 'Dumbbell handle' },
            { value: 'b', label: 'Long bar' },
            { value: 'c', label: 'Long handle' },
          ]}
          onValueChange={onValueChange}
        />
      </SbField>
    </SbWidthProvider>,
  );
  await user.click(screen.getByRole('combobox', { name: 'HANDLE' }));
  await user.keyboard('long h');
  expect(onValueChange).not.toHaveBeenCalled();
  const listbox = screen.getByRole('listbox', { name: 'HANDLE' });
  expect(listbox.getAttribute('aria-activedescendant')).toBe(screen.getByRole('option', { name: 'Long handle' }).id);
  // After a pause, Space picks again.
  await new Promise((resolve) => setTimeout(resolve, 600));
  await user.keyboard(' ');
  expect(onValueChange).toHaveBeenCalledWith('c');
});

test('a letter, then Space at once: no label goes on with a space there, so Space picks', async () => {
  const user = userEvent.setup();
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  field().focus();
  await user.keyboard('c ');
  expect(onValueChange).toHaveBeenCalledWith('chest');
});

test("the list's own scrolling does not measure the field again; a scroll elsewhere does", async () => {
  const user = userEvent.setup();
  render(<Held />);
  await user.click(field());
  const measured = vi.spyOn(field(), 'getBoundingClientRect');
  fireEvent.scroll(list());
  expect(measured).not.toHaveBeenCalled();
  fireEvent.scroll(document);
  expect(measured).toHaveBeenCalled();
});

test('Tab closes it and goes on from the field', async () => {
  const user = userEvent.setup();
  render(<Held />);
  await user.click(field());
  await user.tab();
  expect(screen.queryByRole('listbox')).toBeNull();
  expect(screen.getByRole('button', { name: 'After' })).toHaveFocus();
});

test('a second click on the field closes it', async () => {
  const user = userEvent.setup();
  render(<Held />);
  await user.click(field());
  await user.click(field());
  expect(screen.queryByRole('listbox')).toBeNull();
});

test("an option's start shows in its row and, chosen, in the field", async () => {
  const user = userEvent.setup();
  render(<Held />);
  await user.click(field());
  expect(within(option('Chest')).getByTestId('icon-chest')).toBeInTheDocument();
  await user.click(option('Chest'));
  expect(within(field()).getByTestId('icon-chest')).toBeInTheDocument();
});

test('with a name, a form sends its value', async () => {
  const user = userEvent.setup();
  const { container } = render(
    <form>
      <Held name="primary" />
    </form>,
  );
  const form = container.querySelector('form')!;
  expect(new FormData(form).get('primary')).toBe('back');
  await user.click(field());
  await user.click(option('Traps'));
  expect(new FormData(form).get('primary')).toBe('traps');
});

test('disabled, it opens nothing', async () => {
  const user = userEvent.setup();
  render(
    <SbField label="TYPE">
      <SbSelect value="a" options={[{ value: 'a', label: 'A' }]} onValueChange={() => {}} disabled />
    </SbField>,
  );
  await user.click(screen.getByRole('combobox', { name: 'TYPE' }));
  expect(screen.queryByRole('listbox')).toBeNull();
});

test('switched off, the value reads in description (AA), the line and chevron faint; a filterable list has row lines', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbSelect.css'), 'utf8').replace(/\s+/g, ' ');
  expect(css).toContain(
    '[data-component="SbSelect"] > button[data-part="control"]:disabled { color: rgb(var(--sb-color-description)); }',
  );
  expect(css).toContain('[data-part="control"]:disabled > [data-part="chevron"] { color: rgb(var(--sb-color-disabled)); }');
  expect(css).toMatch(/\[data-filterable\] \[data-part="option"\] \{ \/\*[^*]*\*\/ border-top: 1px solid/);
});

test('the popover is in the top layer and placed by its field', async () => {
  const user = userEvent.setup();
  const shown = vi.fn();
  HTMLElement.prototype.showPopover = shown;
  HTMLElement.prototype.hidePopover = vi.fn();
  render(<Held />);
  await user.click(field());
  // jsdom hides a popover it cannot show.
  const popover = screen.getByRole('listbox', { hidden: true }).closest<HTMLElement>('[data-part="popover"]')!;
  expect(popover).toHaveAttribute('popover', 'manual');
  expect(shown).toHaveBeenCalled();
  // jsdom lays nothing out: a field at 0 gets its popover 4 px under it, 14rem wide.
  expect(popover.style.top).toBe('4px');
  expect(popover.style.width).toBe('224px');
  delete (HTMLElement.prototype as Partial<HTMLElement>).showPopover;
  delete (HTMLElement.prototype as Partial<HTMLElement>).hidePopover;
});

test('on a phone it is a sheet: a layer named by the field, × closes it, a row picks and closes', async () => {
  const user = userEvent.setup();
  setTestWidth(390);
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  await user.click(field());
  const sheet = screen.getByRole('dialog', { name: 'PRIMARY' });
  expect(sheet).toHaveAttribute('data-part', 'sheet');
  expect(within(sheet).getByRole('listbox', { name: 'PRIMARY' })).toHaveFocus();
  await user.click(within(sheet).getByRole('button', { name: 'Close' }));
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(field()).toHaveFocus();
  await user.click(field());
  await user.click(option('Chest'));
  expect(onValueChange).toHaveBeenCalledWith('chest');
  expect(screen.queryByRole('dialog')).toBeNull();
});

test('its motion is only for those who want it', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbSelect.css'), 'utf8');
  const motion = css.slice(css.indexOf('@media (prefers-reduced-motion: no-preference)'));
  expect(motion).toContain('animation');
  // The field keeps its ring while its list is open; the moved-to row has the fill only.
  expect(css).toMatch(/\[data-part="control"\]\[aria-expanded="true"\] \{[^}]*outline: 2px solid/);
  expect(css).not.toMatch(/\[data-active\][^{]*\{[^}]*outline/);
  expect(css.slice(0, css.indexOf('@media (prefers-reduced-motion: no-preference)'))).not.toMatch(/animation\s*:/);
});

const players: SbOptionItem[] = [
  { value: '', label: 'None' },
  { value: 'media_player.bedroom', label: 'Bedroom speaker', description: 'media_player.bedroom', end: 'Idle' },
  { value: 'media_player.kitchen', label: 'Kitchen speaker', description: 'media_player.kitchen', end: 'Paused' },
  { value: 'media_player.living', label: 'Living room speaker', description: 'media_player.living', end: 'Playing' },
];

function Filtered(props: Partial<SbSelectOneProps> & { width?: number }) {
  const [value, setValue] = useState('media_player.living');
  return (
    <SbWidthProvider>
      <SbField label="MEDIA PLAYER">
        <SbSelect value={value} onValueChange={setValue} options={players} filterable {...props} />
      </SbField>
    </SbWidthProvider>
  );
}

const playerField = () => screen.getByRole('combobox', { name: 'MEDIA PLAYER' });
const search = () => screen.getByRole('combobox', { name: 'Search' });
const rowNames = () => screen.getAllByRole('option').map((row) => row.querySelector('[data-part="label"]')?.textContent);

test('a row shows its second line and its end; the field shows only the label', async () => {
  const user = userEvent.setup();
  render(<Filtered />);
  expect(playerField()).toHaveTextContent(/^Living room speaker$/);
  await user.click(playerField());
  const chosen = screen.getByRole('option', { name: /Living room speaker/ });
  expect(chosen).toHaveAttribute('aria-selected', 'true');
  expect(within(chosen).getByText('media_player.living')).toHaveAttribute('data-part', 'description');
  expect(within(chosen).getByText('Playing')).toHaveAttribute('data-part', 'end');
});

test('filterable: the focus goes to the search field, typing narrows by label or second line', async () => {
  const user = userEvent.setup();
  render(<Filtered />);
  await user.click(playerField());
  expect(search()).toHaveFocus();
  await user.keyboard('KITCH');
  expect(rowNames()).toEqual(['Kitchen speaker']);
  await user.clear(search());
  await user.keyboard('bedroom');
  expect(rowNames()).toEqual(['Bedroom speaker']);
  await user.keyboard('{Enter}');
  expect(playerField()).toHaveTextContent('Bedroom speaker');
  expect(playerField()).toHaveFocus();
});

test('filterable: arrows move in the narrowed list from the search field, Escape closes it', async () => {
  const user = userEvent.setup();
  render(<Filtered />);
  await user.click(playerField());
  await user.keyboard('speaker');
  expect(rowNames()).toEqual(['Bedroom speaker', 'Kitchen speaker', 'Living room speaker']);
  await user.keyboard('{ArrowDown}');
  const activeId = search().getAttribute('aria-activedescendant');
  expect(document.getElementById(activeId!)).toHaveTextContent('Kitchen speaker');
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('listbox')).toBeNull();
  expect(playerField()).toHaveTextContent('Living room speaker');
});

test('a filter that leaves nothing says so', async () => {
  const user = userEvent.setup();
  render(<Filtered />);
  await user.click(playerField());
  await user.keyboard('xyz');
  expect(screen.queryAllByRole('option')).toEqual([]);
  expect(screen.getByText('Nothing matches')).toBeInTheDocument();
});

test('segments between the search and the rows report their choice', async () => {
  const user = userEvent.setup();
  const onSegmentValueChange = vi.fn();
  render(
    <Filtered
      segmentOptions={[
        { value: 'all', label: 'ALL' },
        { value: 'active', label: 'ACTIVE' },
      ]}
      segmentValue="all"
      segmentLabel="Kind"
      onSegmentValueChange={onSegmentValueChange}
    />,
  );
  await user.click(playerField());
  const kinds = screen.getByRole('radiogroup', { name: 'Kind' });
  await user.click(within(kinds).getByRole('radio', { name: 'ACTIVE' }));
  expect(onSegmentValueChange).toHaveBeenCalledWith('active');
  expect(screen.getByRole('listbox')).toBeInTheDocument();
});

test('loading, and a notice with its action, in place of the rows', async () => {
  const user = userEvent.setup();
  const onNoticeAction = vi.fn();
  const { rerender } = render(<Filtered loading />);
  await user.click(playerField());
  expect(screen.getByText('Loading…')).toBeInTheDocument();
  expect(screen.queryAllByRole('option')).toEqual([]);
  rerender(
    <Filtered notice="Can't reach Home Assistant" noticeTone="warning" noticeActionLabel="TRY AGAIN" onNoticeAction={onNoticeAction} />,
  );
  expect(screen.getByText("Can't reach Home Assistant")).toBeInTheDocument();
  expect(screen.queryAllByRole('option')).toEqual([]);
  await user.click(screen.getByRole('button', { name: 'TRY AGAIN' }));
  expect(onNoticeAction).toHaveBeenCalledOnce();
});

test('on a phone the sheet has the search field too', async () => {
  setTestWidth(390);
  const user = userEvent.setup();
  render(<Filtered />);
  await user.click(playerField());
  expect(screen.getByRole('dialog', { name: 'MEDIA PLAYER' })).toBeInTheDocument();
  expect(search()).toHaveFocus();
  await user.keyboard('bed');
  expect(rowNames()).toEqual(['Bedroom speaker']);
  await user.click(screen.getByRole('option', { name: /Bedroom/ }));
  expect(playerField()).toHaveTextContent('Bedroom speaker');
});

test('NONE, pinned, stays pickable beside a notice', async () => {
  const user = userEvent.setup();
  render(
    <Filtered
      options={[{ value: '', label: 'None', pinned: true }, ...players.slice(1)]}
      notice="Can't reach Home Assistant"
    />,
  );
  await user.click(playerField());
  expect(rowNames()).toEqual(['None']);
  expect(screen.getByText("Can't reach Home Assistant")).toBeInTheDocument();
  await user.click(screen.getByRole('option', { name: 'None' }));
  expect(playerField()).toHaveTextContent(/^None$/);
});

test('Escape closes the popover from the segments and the notice\'s button too', async () => {
  const user = userEvent.setup();
  const segments = { segmentOptions: [{ value: 'all', label: 'ALL' }], segmentValue: 'all', segmentLabel: 'Kind', onSegmentValueChange: () => {} };
  const { rerender } = render(<Filtered {...segments} />);
  await user.click(playerField());
  screen.getByRole('radio', { name: 'ALL' }).focus();
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('listbox')).toBeNull();
  expect(playerField()).toHaveFocus();
  rerender(<Filtered notice="Failed" noticeActionLabel="TRY AGAIN" onNoticeAction={() => {}} />);
  await user.click(playerField());
  screen.getByRole('button', { name: 'TRY AGAIN' }).focus();
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('listbox')).toBeNull();
});

test("wider than its field, the popover stays in the content box of the closest data-bounds (SbCard's body)", async () => {
  const user = userEvent.setup();
  HTMLElement.prototype.showPopover = vi.fn();
  HTMLElement.prototype.hidePopover = vi.fn();
  // 1280's media player picker: the card body 253–892 with 24 px padding, the field 584–868, 311 px of labels.
  const rect = vi.spyOn(HTMLElement.prototype, 'getBoundingClientRect').mockImplementation(function (this: HTMLElement) {
    const [left, width] =
      this.dataset.bounds !== undefined
        ? [253, 639]
        : this.getAttribute('role') === 'combobox'
          ? [584, 284]
          : this.dataset.part === 'popover'
            ? [0, 311]
            : [0, 0];
    return { left, width, right: left + width, top: 100, bottom: 144, height: 44, x: left, y: 100, toJSON: () => ({}) };
  });
  render(
    <div data-bounds="" style={{ paddingLeft: '24px', paddingRight: '24px' }}>
      <Held />
    </div>,
  );
  await user.click(field());
  const popover = screen.getByRole('listbox', { hidden: true }).closest<HTMLElement>('[data-part="popover"]')!;
  expect(popover.style.left).toBe('557px');
  expect(popover.style.width).toBe('311px');
  rect.mockRestore();
  delete (HTMLElement.prototype as Partial<HTMLElement>).showPopover;
  delete (HTMLElement.prototype as Partial<HTMLElement>).hidePopover;
});

describe('placePopover', () => {
  const view = { width: 1280, height: 800 };
  test('under the field when the list fits', () => {
    expect(placePopover({ top: 100, bottom: 144, left: 300, width: 400 }, view, 200)).toEqual({
      top: 148,
      left: 300,
      width: 400,
      maxHeight: POPOVER_MAX_PX,
    });
  });
  test('over it where not even two rows fit under it and there is more room above', () => {
    // 144 px under it: two rows fit, so it stays under and scrolls.
    expect(placePopover({ top: 600, bottom: 644, left: 300, width: 400 }, view, 300)).toEqual(
      expect.objectContaining({ top: 648, maxHeight: 144 }),
    );
    expect(placePopover({ top: 680, bottom: 724, left: 300, width: 400 }, view, 300)).toEqual({
      bottom: 124,
      left: 300,
      width: 400,
      maxHeight: POPOVER_MAX_PX,
    });
  });
  test('the search field, segments and notice count: they choose the side and leave the rows the rest', () => {
    const field = { top: 500, bottom: 544, left: 300, width: 400 };
    // 200 px of rows fit under it (244 px of room); with 110 px of head and notice they don't, but two rows do: it
    // stays under the field (over it, it would hide the field's label) and the rows scroll in the 134 px left.
    expect(placePopover(field, view, 200)).toEqual(expect.objectContaining({ top: 548 }));
    expect(placePopover(field, view, 200, 0, 110)).toEqual({ top: 548, left: 300, width: 400, maxHeight: 134 });
    // Not even two rows under it (94 px of room): over it, where there is more.
    expect(placePopover({ ...field, top: 650, bottom: 694 }, view, 200, 0, 110)).toEqual({
      bottom: 154,
      left: 300,
      width: 400,
      maxHeight: POPOVER_MAX_PX,
    });
    // Under it still (above has less room): the rows get what the head and notice leave.
    expect(placePopover({ top: 40, bottom: 84, left: 300, width: 400 }, { width: 1280, height: 400 }, 200, 0, 110)).toEqual(
      { top: 88, left: 300, width: 400, maxHeight: 194 },
    );
  });
  test('as wide as its longest label needs, inside the window', () => {
    expect(placePopover({ top: 100, bottom: 144, left: 300, width: 220 }, view, 200, 300).width).toBe(300);
    expect(placePopover({ top: 100, bottom: 144, left: 300, width: 220 }, { width: 390, height: 800 }, 200, 500)).toEqual(
      expect.objectContaining({ width: 374, left: 8 }),
    );
  });
  test("wider than its field, it stays inside the field's panel: it ends at the panel's edge", () => {
    // 1280's media player picker: the right column's field, 311 px of labels, the panel's content box 277–868.
    const field = { top: 100, bottom: 144, left: 584, width: 284 };
    const panel = { left: 277, right: 868 };
    expect(placePopover(field, view, 200, 311, 0, panel)).toEqual(expect.objectContaining({ left: 557, width: 311 }));
    // The left column's field grows to the right, as it fits there.
    expect(placePopover({ ...field, left: 277 }, view, 200, 311, 0, panel)).toEqual(
      expect.objectContaining({ left: 277, width: 311 }),
    );
    // Never narrower than its field, nor wider than the panel.
    expect(placePopover(field, view, 200, 900, 0, panel)).toEqual(expect.objectContaining({ left: 277, width: 591 }));
  });
  test("up and down, the field's scroller bounds it: at 1024 it opens down, clear of the media bar, its rows scrolling", () => {
    // 1024 × 768: MEDIA PLAYER at 414–458, the page's scroller ends at the media bar (704); 5 rows want 290 px, the
    // search field and segments 116.
    const field = { top: 414, bottom: 458, left: 145, width: 475 };
    const place = placePopover(field, { width: 1024, height: 768 }, 290, 0, 116, { top: 84, bottom: 704 });
    expect(place).toEqual(expect.objectContaining({ top: 462, maxHeight: 704 - 8 - 462 - 116 }));
  });
  test('as tall as the room, at least 14rem wide, inside the window', () => {
    expect(placePopover({ top: 100, bottom: 144, left: 1200, width: 60 }, { width: 1280, height: 400 }, 600)).toEqual({
      top: 148,
      left: 1048,
      width: 224,
      maxHeight: 244,
    });
  });
});

// DESIGN-LANGUAGE "Several of a select" (the ALARM SPEAKERS, owner 2026-12-29).
function Several({ headNote }: { headNote?: string }) {
  const [values, setValues] = useState<string[]>(['media_player.kitchen']);
  return (
    <SbWidthProvider>
      <SbField label="ALARM SPEAKERS">
        <SbSelect
          filterable
          values={values}
          onValuesChange={setValues}
          summary={values.length === 0 ? 'None' : `${values.length} ticked`}
          summaryLabel={values.join(' and ')}
          options={players.map((p) => (p.value === '' ? { ...p, pinned: true } : p))}
          headNote={headNote}
        />
      </SbField>
    </SbWidthProvider>
  );
}

test('several: a pick ticks or unticks and the list stays open; the pinned none unticks all', async () => {
  const user = userEvent.setup();
  render(<Several />);
  const field = screen.getByRole('combobox', { name: 'ALARM SPEAKERS' });
  expect(field).toHaveTextContent('1 ticked');
  await user.click(field);
  const list = screen.getByRole('listbox');
  expect(list).toHaveAttribute('aria-multiselectable', 'true');
  const option = (name: RegExp) => within(list).getByRole('option', { name });
  expect(option(/Kitchen/)).toHaveAttribute('aria-selected', 'true');
  expect(option(/None/)).toHaveAttribute('aria-selected', 'false');
  await user.click(option(/Bedroom/));
  expect(screen.getByRole('listbox')).toBeInTheDocument();
  expect(option(/Bedroom/)).toHaveAttribute('aria-selected', 'true');
  expect(field).toHaveTextContent('2 ticked');
  expect(field).toHaveTextContent('media_player.kitchen and media_player.bedroom');
  await user.click(option(/Kitchen/));
  expect(option(/Kitchen/)).toHaveAttribute('aria-selected', 'false');
  // Enter on the moved-to row ticks it too.
  await user.keyboard('{ArrowDown}{Enter}');
  expect(within(screen.getByRole('listbox')).getAllByRole('option', { selected: true }).length).toBeGreaterThan(0);
  await user.click(option(/None/));
  expect(option(/None/)).toHaveAttribute('aria-selected', 'true');
  expect(field).toHaveTextContent('None');
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('listbox')).toBeNull();
});

test('several: a line at the list top', async () => {
  const user = userEvent.setup();
  render(<Several headNote="8 at most" />);
  await user.click(screen.getByRole('combobox', { name: 'ALARM SPEAKERS' }));
  expect(screen.getByRole('status')).toHaveTextContent('8 at most');
});
