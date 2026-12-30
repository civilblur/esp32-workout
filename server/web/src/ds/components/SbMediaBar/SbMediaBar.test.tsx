import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fireEvent, render, screen, waitFor, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { setTestWidth } from '../../../../test/setup';
import { SbNavigateContext } from '../../foundation/navigation';
import { layOut } from './layOut';
import { SbMediaBar, type SbMediaBarProps, type SbMediaBarTrigger } from './SbMediaBar';

const shuffle: SbMediaBarTrigger = { key: 's', label: 'Shuffle playlist' };
const music: SbMediaBarTrigger = { key: 'w', label: 'Workout music', workoutMusic: true };

function bar(props: Partial<SbMediaBarProps> = {}) {
  const handlers = {
    onPrevious: vi.fn(),
    onPlayPause: vi.fn(),
    onNext: vi.fn(),
    onVolume: vi.fn(),
    onTriggerClick: vi.fn(),
  };
  const view = render(
    <SbMediaBar
      label="Music"
      title="Midnight City"
      artist="M83"
      isPlaying
      positionS={134}
      durationS={243}
      volumePct={45}
      isAvailable
      previousLabel="Previous track"
      nextLabel="Next track"
      playLabel="Pause, playing now, 2:14 of 4:03"
      volumeLabel="Volume"
      volumeUnit="%"
      menuLabel="More music controls"
      triggers={[shuffle, music]}
      {...handlers}
      {...props}
    />,
  );
  return { ...handlers, ...view };
}

const region = () => screen.getByRole('region', { name: 'Music' });
const button = (name: string) => screen.getByRole('button', { name });
const more = () => screen.queryByRole('button', { name: 'More music controls' });

test('the song, the transport and the play ring', async () => {
  const { onPrevious, onPlayPause, onNext } = bar();
  expect(within(region()).getByText('Midnight City')).toBeInTheDocument();
  expect(within(region()).getByText('M83')).toBeInTheDocument();
  await userEvent.click(button('Previous track'));
  await userEvent.click(button('Pause, playing now, 2:14 of 4:03'));
  await userEvent.click(button('Next track'));
  expect(onPrevious).toHaveBeenCalledOnce();
  expect(onPlayPause).toHaveBeenCalledOnce();
  expect(onNext).toHaveBeenCalledOnce();
  // The ring: 134 of 243 s.
  const ring = document.querySelector('[data-part="ring"]');
  expect(ring).toHaveAttribute('data-progress', String(134 / 243));
});

test('paused, play shows; playing, pause', () => {
  const { rerender } = bar({ isPlaying: false, playLabel: 'Play, paused at 2:14 of 4:03' });
  expect(document.querySelector('[data-part="toggle"]')).toHaveAttribute('data-playing', 'false');
  rerender(
    <SbMediaBar
      label="Music"
      title="Midnight City"
      artist="M83"
      isPlaying
      positionS={0}
      durationS={null}
      volumePct={45}
      isAvailable
      previousLabel="Previous track"
      nextLabel="Next track"
      playLabel="Pause, playing now"
      volumeLabel="Volume"
      volumeUnit="%"
      menuLabel="More music controls"
      onPrevious={() => {}}
      onPlayPause={() => {}}
      onNext={() => {}}
      onVolume={() => {}}
    />,
  );
  expect(document.querySelector('[data-part="toggle"]')).toHaveAttribute('data-playing', 'true');
  // No duration: the ring is there, with nothing of it lit.
  expect(document.querySelector('[data-part="ring"]')).toHaveAttribute('data-progress', '0');
});

test('wide: the triggers with their labels in their order, and volume, no ⋯ when all fit', async () => {
  setTestWidth(1280);
  const { onTriggerClick } = bar();
  const shown = within(region())
    .getAllByRole('button')
    .filter((b) => b.dataset.part === 'trigger');
  expect(shown.map((b) => b.textContent)).toEqual(['Shuffle playlist', 'Workout music']);
  expect(shown.map((b) => b.getAttribute('aria-label') ?? b.textContent)).toEqual(['Shuffle playlist', 'Workout music']);
  expect(screen.getByRole('slider', { name: 'Volume' })).toHaveValue('45');
  expect(within(region()).getByText('45 %')).toBeInTheDocument();
  expect(more()).toBeNull();
  await userEvent.click(button('Workout music'));
  expect(onTriggerClick).toHaveBeenCalledExactlyOnceWith('w');
});

test('wide: what does not fit beside the song, even as glyphs, goes into More music controls, the workout music kept first', async () => {
  setTestWidth(1280);
  const many = Array.from({ length: 14 }, (_, i) => ({ key: `t${i}`, label: `Trigger number ${i}` }));
  const { onTriggerClick } = bar({ triggers: [...many, music] });
  const inBar = within(region())
    .getAllByRole('button')
    .filter((b) => b.dataset.part === 'trigger')
    .map((b) => b.getAttribute('aria-label') ?? b.textContent);
  expect(inBar[0]).toBe('Trigger number 0');
  expect(inBar).toContain('Workout music');
  expect(inBar.length).toBeLessThan(15);
  await userEvent.click(more()!);
  const menu = screen.getByRole('menu', { name: 'More music controls' });
  const items = within(menu).getAllByRole('menuitem');
  expect(items.length + inBar.length).toBe(15);
  // Volume stays in the bar while it is wide.
  expect(within(menu).queryByRole('slider')).toBeNull();
  await userEvent.click(items[0]!);
  expect(onTriggerClick).toHaveBeenCalledOnce();
  expect(screen.queryByRole('menu')).toBeNull();
});

test('medium: every trigger button as its glyph, named by its label, in its order; VOLUME in ⋯', async () => {
  setTestWidth(768);
  const { onVolume } = bar();
  const inBar = within(region())
    .getAllByRole('button')
    .filter((b) => b.dataset.part === 'trigger');
  expect(inBar.map((b) => b.getAttribute('aria-label'))).toEqual(['Shuffle playlist', 'Workout music']);
  expect(inBar.map((b) => b.textContent)).toEqual(['', '']);
  expect(screen.queryByRole('slider')).toBeNull();
  await userEvent.click(more()!);
  expect(more()).toHaveAttribute('aria-expanded', 'true');
  const menu = screen.getByRole('menu', { name: 'More music controls' });
  expect(within(menu).queryByRole('menuitem')).toBeNull();
  expect(within(menu).getByText('Volume')).toBeInTheDocument();
  fireEvent.change(within(menu).getByRole('slider', { name: 'Volume' }), { target: { value: '60' } });
  expect(onVolume).toHaveBeenCalledExactlyOnceWith(60);
});

test('phone: the trigger buttons as their glyphs alone, named by their labels, as many as fit (390 px: one)', () => {
  setTestWidth(390);
  bar();
  const glyph = button('Workout music');
  expect(glyph).toHaveTextContent('');
  expect(glyph.dataset.part).toBe('trigger');
  expect(within(region()).queryByRole('button', { name: 'Shuffle playlist' })).toBeNull();
  expect(more()).toBeInTheDocument();
});

test('wide: when the labels do not all fit, every trigger button still beside the song, the workout music one as its glyph first (owner 2026-12-29)', () => {
  // Wide, the test's bar 1024 px (its room too): the three labels need more than the room left beside the song; the
  // two bolts keep theirs, so no two glyphs look alike.
  setTestWidth(1024);
  bar({ triggers: [shuffle, music, { key: 'l', label: 'Lights down' }] });
  const inBar = within(region())
    .getAllByRole('button')
    .filter((b) => b.dataset.part === 'trigger');
  expect(inBar.map((b) => b.textContent)).toEqual(['Shuffle playlist', '', 'Lights down']);
  expect(inBar.map((b) => b.getAttribute('aria-label'))).toEqual([null, 'Workout music', null]);
  expect(inBar.map((b) => b.dataset.glyphOnly)).toEqual([undefined, 'true', undefined]);
  // A glyph alone is named on a pointer's hover too.
  expect(inBar[1]!.title).toBe('Workout music');
  // Volume stays in the bar, and nothing is left for ⋯.
  expect(screen.getByRole('slider', { name: 'Volume' })).toBeInTheDocument();
  expect(more()).toBeNull();
});

test('More music controls closes on ⋯ again, Escape and a press outside', async () => {
  setTestWidth(390);
  bar();
  const user = userEvent.setup();
  await user.click(more()!);
  await user.click(more()!);
  expect(screen.queryByRole('menu')).toBeNull();
  await user.click(more()!);
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('menu')).toBeNull();
  expect(more()).toHaveFocus();
  await user.click(more()!);
  fireEvent.pointerDown(document.body);
  expect(screen.queryByRole('menu')).toBeNull();
});

test('More music controls closes on a press anywhere outside it, the rest of the bar too, and not on one in it', async () => {
  setTestWidth(768);
  bar({ triggers: [shuffle, music, { key: 'l', label: 'Lights down' }] });
  const user = userEvent.setup();
  await user.click(more()!);
  fireEvent.pointerDown(within(screen.getByRole('menu')).getByRole('slider', { name: 'Volume' }));
  expect(screen.getByRole('menu')).toBeInTheDocument();
  fireEvent.pointerDown(within(region()).getByText('Midnight City'));
  expect(screen.queryByRole('menu')).toBeNull();
});

test('More music controls closes after a trigger runs, from the menu or from the bar', async () => {
  setTestWidth(390);
  const { onTriggerClick } = bar({ triggers: [shuffle, music] });
  const user = userEvent.setup();
  await user.click(more()!);
  await user.click(within(screen.getByRole('menu')).getByRole('menuitem', { name: 'Shuffle playlist' }));
  expect(onTriggerClick).toHaveBeenLastCalledWith('s');
  expect(screen.queryByRole('menu')).toBeNull();
  await user.click(more()!);
  fireEvent.click(within(region()).getByRole('button', { name: 'Workout music' }));
  expect(onTriggerClick).toHaveBeenLastCalledWith('w');
  expect(screen.queryByRole('menu')).toBeNull();
});

test('a tap being sent: the button is pressed and takes no second tap; failed: a warn outline, its glyph kept', async () => {
  setTestWidth(1280);
  const { onTriggerClick, rerender } = bar({ triggers: [shuffle, { ...music, busy: true }] });
  const sending = button('Workout music');
  expect(sending).toHaveAttribute('aria-busy', 'true');
  await userEvent.click(sending);
  expect(onTriggerClick).not.toHaveBeenCalled();
  rerender(
    <SbMediaBar
      label="Music"
      title="Midnight City"
      artist="M83"
      isPlaying
      positionS={0}
      durationS={243}
      volumePct={45}
      isAvailable
      previousLabel="Previous track"
      nextLabel="Next track"
      playLabel="Pause"
      volumeLabel="Volume"
      volumeUnit="%"
      menuLabel="More music controls"
      onPrevious={() => {}}
      onPlayPause={() => {}}
      onNext={() => {}}
      onVolume={() => {}}
      triggers={[shuffle, { ...music, failed: true }]}
      status={{ title: 'Workout music', description: "Home Assistant couldn't run it", tone: 'warning' }}
    />,
  );
  const failed = button('Workout music');
  expect(failed).toHaveAttribute('data-failed');
  expect(failed.querySelector('svg')).toBeInTheDocument();
  expect(within(region()).getByText("Home Assistant couldn't run it")).toHaveAttribute('data-tone', 'warning');
  expect(within(region()).queryByText('Midnight City')).toBeNull();
});

test('no player: transport and volume off, play without its ring; the triggers still work; the notice is a link', async () => {
  setTestWidth(1280);
  const navigate = vi.fn((_href: string, event: { preventDefault: () => void }) => event.preventDefault());
  const onTriggerClick = vi.fn();
  render(
    <SbNavigateContext value={navigate}>
      <SbMediaBar
        label="Music"
        title=""
        artist=""
        isPlaying={false}
        positionS={null}
        durationS={null}
        volumePct={null}
        isAvailable={false}
        previousLabel="Previous track"
        nextLabel="Next track"
        playLabel="Play"
        volumeLabel="Volume"
        volumeUnit="%"
        menuLabel="More music controls"
        onPrevious={() => {}}
        onPlayPause={() => {}}
        onNext={() => {}}
        onVolume={() => {}}
        triggers={[shuffle, music]}
        onTriggerClick={onTriggerClick}
        notice="Choose a media player in Settings"
        noticeHref="/settings"
      />
    </SbNavigateContext>,
  );
  for (const name of ['Previous track', 'Play', 'Next track']) expect(button(name)).toBeDisabled();
  expect(screen.getByRole('slider', { name: 'Volume' })).toBeDisabled();
  expect(document.querySelector('[data-part="ring"]')).toBeNull();
  await userEvent.click(button('Workout music'));
  expect(onTriggerClick).toHaveBeenCalledWith('w');
  await userEvent.click(screen.getByRole('link', { name: 'Choose a media player in Settings' }));
  expect(navigate).toHaveBeenCalledWith('/settings', expect.anything());
});

test('disabled (Home Assistant away): every control off, the notice in the song’s place and the triggers’ room', () => {
  setTestWidth(1280);
  bar({ disabled: true, isAvailable: false, notice: "Can't reach Home Assistant", noticeHref: '/settings' });
  for (const name of ['Previous track', 'Next track']) expect(button(name)).toBeDisabled();
  // The trigger buttons leave the bar while off, so the notice keeps one line; ⋯ only where it shows when on.
  for (const name of ['Shuffle playlist', 'Workout music']) {
    expect(within(region()).queryByRole('button', { name })).toBeNull();
  }
  expect(more()).toBeNull();
  expect(screen.getByRole('link', { name: "Can't reach Home Assistant" })).toHaveAttribute('href', '/settings');
  expect(within(region()).queryByText('Midnight City')).toBeNull();
  expect(within(region()).queryByText('45 %')).toBeNull();
});

test('phone, disabled: the notice takes the transport’s room', () => {
  setTestWidth(390);
  bar({ disabled: true, isAvailable: false, notice: 'Log in to Home Assistant first', noticeHref: '/settings' });
  expect(screen.queryByRole('button', { name: 'Previous track' })).toBeNull();
  expect(screen.getByRole('link', { name: 'Log in to Home Assistant first' })).toBeInTheDocument();
  expect(more()).toBeDisabled();
});

test('the sizes are the mockups', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbMediaBar.css'), 'utf8');
  for (const rule of ['height: 64px;', 'width: 44px;', 'min-width: 8rem;', 'width: 18rem;', 'width: 96px;']) {
    expect(css).toContain(rule);
  }
});

test('it takes className, ref and attributes', () => {
  const ref = { current: null as HTMLDivElement | null };
  bar({ className: 'own', id: 'music', ref });
  expect(ref.current).toBe(region());
  expect(region()).toHaveClass('own');
  expect(region()).toHaveAttribute('id', 'music');
});

test('More music controls: the arrow keys, Home and End move between its triggers; volume keeps its own', async () => {
  setTestWidth(390);
  bar({ triggers: [shuffle, music, { key: 'l', label: 'Lights down' }, { key: 'f', label: 'Fan on' }] });
  const user = userEvent.setup();
  await user.click(more()!);
  const menu = screen.getByRole('menu', { name: 'More music controls' });
  const [first, second, third] = within(menu).getAllByRole('menuitem');
  expect(first).toHaveFocus();
  await user.keyboard('{ArrowDown}');
  expect(second).toHaveFocus();
  await user.keyboard('{End}');
  expect(third).toHaveFocus();
  await user.keyboard('{ArrowDown}');
  expect(first).toHaveFocus();
  await user.keyboard('{ArrowUp}');
  expect(third).toHaveFocus();
  await user.keyboard('{Home}');
  expect(first).toHaveFocus();
  const slider = within(menu).getByRole('slider', { name: 'Volume' });
  slider.focus();
  await user.keyboard('{ArrowDown}');
  expect(slider).toHaveFocus();
});

describe('what fits beside the song', () => {
  const sample = [shuffle, music];

  const glyphs = (layout: { glyphs: Set<SbMediaBarTrigger> }) => [...layout.glyphs].map((t) => t.label);

  test("the mockup's measures: 1280 both triggers with labels and volume; 1024 both, the workout music one as its glyph", () => {
    // The bar's content box: 1280 − the 220 px side menu − 20 + 32 px insets; 1024 − the 96 px rail − 12 + 24.
    expect([...layOut(sample, true, 1008).shown].map((t) => t.label).sort()).toEqual(['Shuffle playlist', 'Workout music']);
    expect(glyphs(layOut(sample, true, 1008))).toEqual([]);
    expect([...layOut(sample, true, 892).shown].map((t) => t.label)).toEqual(['Workout music', 'Shuffle playlist']);
    expect(glyphs(layOut(sample, true, 892))).toEqual(['Workout music']);
    expect(layOut(sample, true, 892).volumeInBar).toBe(true);
  });

  test('with the drawn widths: a label narrower than its estimate still fits; where labels do not all fit, the workout music one turns into its glyph first', () => {
    const lights: SbMediaBarTrigger = { key: 'l', label: 'Lights down' };
    const three = [shuffle, music, lights];
    // As Chromium draws them at 1280: "Shuffle playlist" 217 px, where 16 characters estimate 250.
    const drawn = new Map([
      ['Shuffle playlist', 217],
      ['Workout music', 197],
      ['Lights down', 181],
    ]);
    // 1008 − 140 − 128 − 188 − 32 = 520 beside the song: three labels (213 + 233 + 197 with gaps) need more; the
    // bolts keep theirs, the workout music one is its glyph.
    expect(layOut(three, true, 1008, drawn).shown.size).toBe(3);
    expect(glyphs(layOut(three, true, 1008, drawn))).toEqual(['Workout music']);
    // 948: 460 beside the song. The two estimated (217 + 250) need more; drawn (217 + 233) they fit with their labels.
    const labelled = (widths?: Map<string, number>) => layOut(sample, true, 948, widths).glyphs.size === 0;
    expect(labelled()).toBe(false);
    expect(labelled(drawn)).toBe(true);
    // A label not measured (0: not laid out) is estimated.
    expect(labelled(new Map([['Shuffle playlist', 0], ['Workout music', 197]]))).toBe(false);
    // Drawn still too wide: each drop turns the last labelled one into its glyph, then moves the last fitted into ⋯.
    expect(glyphs(layOut(sample, true, 948, drawn, 1))).toEqual(['Workout music']);
    expect(glyphs(layOut(sample, true, 948, drawn, 2)).sort()).toEqual(['Shuffle playlist', 'Workout music']);
    expect(layOut(sample, true, 948, drawn, 2).shown.size).toBe(2);
    expect([...layOut(sample, true, 948, drawn, 3).shown].map((t) => t.label)).toEqual(['Workout music']);
  });

  test('the bar measures its trigger buttons, drawn hidden, and fits them by those widths', async () => {
    // The test's resize observer reports this as the bar's room too: 948, where only the drawn widths fit both labels.
    setTestWidth(948);
    const drawn: Record<string, number> = { 'Shuffle playlist': 217, 'Workout music': 197 };
    const rect = vi.spyOn(HTMLElement.prototype, 'getBoundingClientRect').mockImplementation(function (this: HTMLElement) {
      const width = drawn[this.dataset.label ?? ''] ?? 0;
      return { width, height: 44, top: 0, left: 0, right: width, bottom: 44, x: 0, y: 0, toJSON: () => ({}) };
    });
    bar();
    await waitFor(() => expect(within(region()).getByRole('button', { name: 'Shuffle playlist' })).toHaveTextContent('Shuffle playlist'));
    expect(more()).toBeNull();
    // The measured copies are hidden from the read-out.
    expect(document.querySelector('[data-part="measure"]')).toHaveAttribute('aria-hidden', 'true');
    rect.mockRestore();
  });

  test('the song keeps room for the widest status line: labels that would leave it less turn into glyphs, then go into ⋯', () => {
    const drawn = new Map([
      ['Shuffle playlist', 217],
      ['Workout music', 197],
    ]);
    const at = (songPx: number) => layOut(sample, true, 1008, drawn, 0, songPx);
    // 8rem: both fit with their labels; "Home Assistant couldn't run it" at 214 px: the workout music one as its
    // glyph; 600 px: none.
    expect(glyphs(at(0))).toEqual([]);
    expect(at(0).shown.size).toBe(2);
    expect(glyphs(at(214))).toEqual(['Workout music']);
    expect(at(214).shown.size).toBe(2);
    expect(at(600).shown.size).toBe(0);
  });

  test('the bar measures its status lines, drawn hidden on one line, and keeps the song that room', async () => {
    setTestWidth(1008);
    const drawn: Record<string, number> = { 'Shuffle playlist': 217, 'Workout music': 197 };
    const rect = vi.spyOn(HTMLElement.prototype, 'getBoundingClientRect').mockImplementation(function (this: HTMLElement) {
      const width =
        this.dataset.part === 'status-text' ? (this.dataset.text === 'Not run' ? 214 : 40) : (drawn[this.dataset.label ?? ''] ?? 0);
      return { width, height: 44, top: 0, left: 0, right: width, bottom: 44, x: 0, y: 0, toJSON: () => ({}) };
    });
    bar({ statusTexts: ['Done', 'Not run'] });
    // Both labels no longer fit beside it: the workout music one as its glyph.
    await waitFor(() => expect(within(region()).getByRole('button', { name: 'Workout music' })).toHaveTextContent(''));
    expect(within(region()).getByRole('button', { name: 'Shuffle playlist' })).toHaveTextContent('Shuffle playlist');
    // Drawn from an attribute: no second match for the words on the page.
    expect(region()).not.toHaveTextContent('Not run');
    rect.mockRestore();
  });

  test('under 900 px: the trigger buttons as glyphs, as many as fit, volume in ⋯; a phone with its tighter room', () => {
    // 700 - 140 - 128 - 32 - 44 = 356: five 64 px glyphs; the sample's two both fit, the workout music one first.
    expect([...layOut(sample, false, 700).shown].map((t) => t.label)).toEqual(['Workout music', 'Shuffle playlist']);
    expect(layOut(sample, false, 700).volumeInBar).toBe(false);
    expect(layOut([shuffle], false, 700).shown.size).toBe(1);
    // 400: 56 px, no glyph's room.
    expect(layOut(sample, false, 400).shown.size).toBe(0);
    // The 390 px phone's 378: 378 − 140 − 96 − 4 − 48 − 4 = 86, one 52 px glyph; 430 px: two.
    const phone = (px: number, triggers = sample) => [...layOut(triggers, false, px, new Map(), 0, 0, true).shown].map((t) => t.label);
    expect(phone(378)).toEqual(['Workout music']);
    expect(phone(418)).toEqual(['Workout music', 'Shuffle playlist']);
    // Not only the workout music one: the first in order when there is none.
    expect(phone(378, [shuffle])).toEqual(['Shuffle playlist']);
    expect(glyphs(layOut(sample, false, 378, new Map(), 0, 0, true))).toEqual(['Workout music']);
  });

  test('drawn wider than its room: one more goes into ⋯ until it fits', async () => {
    setTestWidth(1280);
    const trigger = (el: Element) => el.querySelectorAll('button[data-part="trigger"]').length;
    const scroll = vi.spyOn(HTMLElement.prototype, 'scrollWidth', 'get').mockImplementation(function (this: HTMLElement) {
      return this.dataset.component === 'SbMediaBar' ? 1000 + 100 * trigger(this) : 0;
    });
    const client = vi.spyOn(HTMLElement.prototype, 'clientWidth', 'get').mockImplementation(function (this: HTMLElement) {
      return this.dataset.component === 'SbMediaBar' ? 1100 : 0;
    });
    bar({ triggers: [shuffle, music, { key: 'l', label: 'Lights down' }] });
    await waitFor(() =>
      expect(within(region()).getAllByRole('button').filter((b) => b.dataset.part === 'trigger')).toHaveLength(1),
    );
    expect(more()).toBeInTheDocument();
    scroll.mockRestore();
    client.mockRestore();
  });
});
