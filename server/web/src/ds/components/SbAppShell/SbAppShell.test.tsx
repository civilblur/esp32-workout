import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { act, fireEvent, render, screen, waitFor, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { setTestWidth } from '../../../../test/setup';
import { SbLayer } from '../SbLayer';
import { SbPage } from '../SbPage';
import { SbTable } from '../SbTable';
import { SbAppShell, type SbAppShellProps, type SbNavItem } from './SbAppShell';

const item = (label: string, current = false): SbNavItem => ({
  key: label,
  label,
  icon: 'stats',
  href: `/${label.toLowerCase()}`,
  current,
});

const nav = ['DASHBOARD', 'STATS', 'ROUTINES', 'EXERCISES', 'EQUIPMENT', 'SETTINGS'].map((label) =>
  item(label, label === 'STATS'),
);
const phoneNav = ['HOME', 'STATS', 'ROUTINES', 'EXERCISES', 'MORE'].map((label) => item(label, label === 'STATS'));

function shell(props: Partial<SbAppShellProps> = {}) {
  return (
    <SbAppShell brand="SIBYL SYSTEM OS" navLabel="Main" nav={nav} phoneNav={phoneNav} foot={<span>alex</span>} {...props}>
      {props.children ?? <input aria-label="draft" />}
    </SbAppShell>
  );
}

const links = () => within(screen.getByRole('navigation', { name: 'Main' })).getAllByRole('link');
const part = (name: string) => document.querySelector(`[data-part="${name}"]`);

test('wide shows the side menu', () => {
  setTestWidth(1280);
  render(shell());
  expect(screen.getAllByRole('navigation')).toHaveLength(1);
  expect(links().map((link) => link.textContent)).toEqual(nav.map((entry) => entry.label));
  expect(links()[1]).toHaveAttribute('href', '/stats');
  expect(part('side')).toHaveTextContent('SIBYL SYSTEM OS');
  expect(part('foot')).toHaveTextContent('alex');
  expect(part('tabs')).toBeNull();
});

test.each([390, 700])('%i px shows the tab bar with five tabs, and no side menu', (width) => {
  setTestWidth(width);
  render(shell());
  expect(screen.getAllByRole('navigation')).toHaveLength(1);
  expect(links().map((link) => link.textContent)).toEqual(['HOME', 'STATS', 'ROUTINES', 'EXERCISES', 'MORE']);
  expect(part('side')).toBeNull();
  expect(screen.queryByText('alex')).toBeNull();
});

test.each([1280, 390])('the current item is the current page at %i px', (width) => {
  setTestWidth(width);
  render(shell());
  const current = links().filter((link) => link.getAttribute('aria-current') === 'page');
  expect(current.map((link) => link.textContent)).toEqual(['STATS']);
  expect(links()[0]).not.toHaveAttribute('aria-current');
  expect(links()[0]).toHaveClass('sb-state-layer');
});

test('the content is the main landmark, scrolls in SbScroll, and keeps its state across widths', async () => {
  const viewportRef = createRef<HTMLDivElement>();
  render(shell({ viewportRef }));
  const input = screen.getByRole('textbox', { name: 'draft' });
  expect(screen.getByRole('main')).toContainElement(input);
  expect(viewportRef.current).toHaveAttribute('data-component', 'SbScroll');
  expect(viewportRef.current).toContainElement(input);
  await userEvent.type(input, 'abc');
  setTestWidth(390);
  expect(screen.getByRole('textbox', { name: 'draft' })).toBe(input);
  expect(input).toHaveValue('abc');
});

test('a plain click goes to onNavigate; a modified one is left to the browser', async () => {
  const onNavigate = vi.fn((_href: string, event: { preventDefault: () => void }) => event.preventDefault());
  render(shell({ onNavigate }));
  // jsdom cannot follow a link; this runs after the shell's own handler.
  const stay = (event: Event) => event.preventDefault();
  document.addEventListener('click', stay);
  await userEvent.click(screen.getByRole('link', { name: 'ROUTINES' }));
  expect(onNavigate).toHaveBeenCalledExactlyOnceWith('/routines', expect.anything());
  const user = userEvent.setup();
  await user.keyboard('{Meta>}');
  await user.click(screen.getByRole('link', { name: 'ROUTINES' }));
  await user.keyboard('{/Meta}');
  expect(onNavigate).toHaveBeenCalledTimes(1);
  document.removeEventListener('click', stay);
});

test("a page's back link and breadcrumb go to onNavigate too", async () => {
  const onNavigate = vi.fn((_href: string, event: { preventDefault: () => void }) => event.preventDefault());
  render(
    shell({
      onNavigate,
      children: (
        <SbPage title="B" back={{ label: 'BACK', href: '/back' }} breadcrumb={{ label: 'CRUMB', href: '/crumb' }}>
          x
        </SbPage>
      ),
    }),
  );
  await userEvent.click(screen.getByRole('link', { name: 'CRUMB' }));
  setTestWidth(390);
  await userEvent.click(screen.getByRole('link', { name: 'BACK' }));
  expect(onNavigate.mock.calls.map(([href]) => href)).toEqual(['/crumb', '/back']);
});

test('it declares the sb-shell container and takes className, ref and attributes', () => {
  const ref = createRef<HTMLDivElement>();
  render(shell({ ref, className: 'own', id: 'app' }));
  const root = document.querySelector('[data-component="SbAppShell"]');
  expect(ref.current).toBe(root);
  expect(root).toHaveClass('own');
  expect(root).toHaveAttribute('id', 'app');
  expect(root?.parentElement).toHaveClass('@container/sb-shell');
  expect(root?.parentElement).toHaveAttribute('data-component', 'SbWidthProvider');
});

const forms = (
  <SbPage title="Stats">
    <SbTable caption="Sets" columns={[{ key: 'a', header: 'A', render: () => '1' }]} rows={[{ id: '1' }]} rowKey={(row) => row.id} />
    <SbLayer open title="Load" onClose={() => {}}>
      body
    </SbLayer>
  </SbPage>
);

test('at 390 px a page in the shell gets the phone forms', () => {
  setTestWidth(390);
  render(shell({ children: forms }));
  expect(screen.getByRole('list', { name: 'Sets' })).toBeInTheDocument();
  expect(screen.queryByRole('table')).toBeNull();
  expect(screen.getByRole('dialog')).toHaveAttribute('data-phone', 'true');
});

test('at 1280 px it gets the wide forms', () => {
  setTestWidth(1280);
  render(shell({ children: forms }));
  expect(screen.getByRole('table', { name: 'Sets' })).toBeInTheDocument();
  expect(screen.getByRole('dialog')).not.toHaveAttribute('data-phone');
});

test('the sizes are the mockups', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbAppShell.css'), 'utf8');
  for (const rule of ['height: 100dvh;', 'width: 220px;', 'height: 64px;']) {
    expect(css).toContain(rule);
  }
});

// A rule inside `@layer components` loses to the type utility on the same element.
test("the tab label's tracking beats its type utility", () => {
  const css = readFileSync(join(import.meta.dirname, 'SbAppShell.css'), 'utf8');
  expect(css.split(/^}$/m).slice(1).join()).toContain('letter-spacing: 0.04em;');
});

test('a tab goes to onNavigate; a middle click is left to the browser', async () => {
  setTestWidth(390);
  const onNavigate = vi.fn((_href: string, event: { preventDefault: () => void }) => event.preventDefault());
  render(shell({ onNavigate }));
  const tab = screen.getByRole('link', { name: 'MORE' });
  await userEvent.pointer({ keys: '[MouseMiddle]', target: tab });
  expect(onNavigate).not.toHaveBeenCalled();
  await userEvent.click(tab);
  expect(onNavigate).toHaveBeenCalledExactlyOnceWith('/more', expect.anything());
});

test('under a top bar, focus scrolls clear of it', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbAppShell.css'), 'utf8');
  expect(css).toMatch(/:not\(\[data-width="wide"\]\)[^{]*SbScroll[^{]*\{[^}]*scroll-padding-block-start: 56px;/);
});

test('the marker slides to a new current item, and jumps with the items on a resize', () => {
  setTestWidth(1280);
  // jsdom lays nothing out: the current item's top is what the test says.
  let top = 40;
  const offsetTop = vi
    .spyOn(HTMLElement.prototype, 'offsetTop', 'get')
    .mockImplementation(function (this: HTMLElement) {
      return this.getAttribute('aria-current') === 'page' ? top : 0;
    });
  const { rerender } = render(shell());
  const marker = () => document.querySelector<HTMLElement>('[data-part="marker"]')!;
  expect(marker().style.getPropertyValue('--sb-app-shell-marker-offset')).toBe('40px');
  expect(marker()).not.toHaveAttribute('data-instant');
  // The list resizes and the item moves: the marker jumps with it.
  top = 52;
  setTestWidth(1280);
  expect(marker().style.getPropertyValue('--sb-app-shell-marker-offset')).toBe('52px');
  expect(marker()).toHaveAttribute('data-instant');
  // Another item opened: it slides.
  top = 100;
  rerender(shell({ nav: nav.map((entry) => ({ ...entry, current: entry.label === 'ROUTINES' })) }));
  expect(marker().style.getPropertyValue('--sb-app-shell-marker-offset')).toBe('100px');
  expect(marker()).not.toHaveAttribute('data-instant');
  offsetTop.mockRestore();
});

test("the menu rail's MENU opens the side menu itself as a layer; picking an item goes there and closes it", async () => {
  setTestWidth(1024);
  const onNavigate = vi.fn();
  render(shell({ onNavigate }));
  const menu = screen.getByRole('button', { name: 'Open menu' });
  expect(menu).toHaveAttribute('aria-expanded', 'false');
  await userEvent.click(menu);
  const layer = screen.getByRole('dialog', { name: 'MENU' });
  expect(within(layer).getAllByRole('link').map((link) => link.textContent)).toEqual(nav.map((entry) => entry.label));
  // Its foot too: the device status and the account.
  expect(within(layer).getByText('alex')).toBeInTheDocument();
  await userEvent.click(within(layer).getByRole('link', { name: 'ROUTINES' }));
  // The layer closes first, the focus back on MENU, and then the shell goes: a leave guard's confirm that the move
  // opens takes MENU as its opener, not a link that is gone.
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(menu).toHaveFocus();
  await waitFor(() => expect(onNavigate).toHaveBeenCalledWith('/routines', expect.anything()));
  // Escape closes it as well, the focus back on MENU.
  await userEvent.click(menu);
  await userEvent.keyboard('{Escape}');
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(menu).toHaveFocus();
});

test("the rail's labels are the side menu's own: the word seen is the link's name (WCAG 2.5.3)", () => {
  setTestWidth(1024);
  render(shell());
  const side = document.querySelector('[data-part="side"]')!;
  for (const link of within(side as HTMLElement).getAllByRole('link')) {
    expect(link).toHaveAccessibleName(link.textContent!);
  }
  expect(side.querySelector('[data-part="item"] [aria-hidden="true"]:not(svg)')).toBeNull();
  const css = readFileSync(join(__dirname, 'SbAppShell.css'), 'utf8');
  expect(css).toMatch(/@container sb-shell \(width < 1280px\)/);
  expect(css).not.toContain('clip-path: inset(50%)');
});

test('the menu layer does not come back by itself after the shell leaves the rail and returns', async () => {
  setTestWidth(1024);
  render(shell());
  await userEvent.click(screen.getByRole('button', { name: 'Open menu' }));
  expect(screen.getByRole('dialog', { name: 'MENU' })).toBeInTheDocument();
  setTestWidth(700);
  expect(screen.queryByRole('dialog')).toBeNull();
  setTestWidth(1024);
  expect(screen.queryByRole('dialog')).toBeNull();
});

test('a modified click on a menu item (a new tab) leaves the menu open and the shell where it is', async () => {
  setTestWidth(1024);
  const onNavigate = vi.fn();
  render(shell({ onNavigate }));
  await userEvent.click(screen.getByRole('button', { name: 'Open menu' }));
  const layer = screen.getByRole('dialog', { name: 'MENU' });
  fireEvent.click(within(layer).getByRole('link', { name: 'ROUTINES' }), { ctrlKey: true });
  await act(async () => {});
  expect(screen.getByRole('dialog', { name: 'MENU' })).toBeInTheDocument();
  expect(onNavigate).not.toHaveBeenCalled();
});

const pill = { label: 'Routine B · B1', href: '/session', ariaLabel: 'Running session, Routine B, variant B1' };
const pillLink = () => screen.getByRole('link', { name: pill.ariaLabel });

test('wide: the pill is the side menu\'s first item, over a divider', () => {
  setTestWidth(1280);
  render(shell({ pill: { ...pill, current: true }, nav: nav.map((each) => ({ ...each, current: false })) }));
  const side = document.querySelector('[data-part="nav"]') as HTMLElement;
  const items = within(side).getAllByRole('link');
  expect(items[0]).toBe(pillLink());
  expect(items[0]).toHaveAttribute('aria-current', 'page');
  expect(items[0]).toHaveAttribute('href', '/session');
  expect(items[0]!.nextElementSibling).toHaveAttribute('data-component', 'SbDivider');
});

test('wide: a pill without an address is the words alone', () => {
  setTestWidth(1280);
  render(shell({ pill: { label: pill.label, ariaLabel: pill.ariaLabel } }));
  expect(screen.getByText(pill.label)).toBeInTheDocument();
  expect(screen.queryByRole('link', { name: pill.ariaLabel })).not.toBeInTheDocument();
});

test.each([390, 700])('%i px: the pill is at the end of the page\'s top bar, not among the tabs', (width) => {
  setTestWidth(width);
  render(shell({ pill, children: <SbPage title="Stats">body</SbPage> }));
  expect(pillLink().closest('[data-part="bar"]')).toBeInTheDocument();
  expect(screen.getAllByRole('link', { name: pill.ariaLabel })).toHaveLength(1);
});

test('390 px: a page with hidePill has none', () => {
  setTestWidth(390);
  render(shell({ pill, children: <SbPage title="Stats" hidePill>body</SbPage> }));
  expect(screen.queryByRole('link', { name: pill.ariaLabel })).not.toBeInTheDocument();
});

test("the rail's MENU layer has the pill, marked there too; a tap closes the menu and goes", async () => {
  setTestWidth(1000);
  const onNavigate = vi.fn((_href: string, event: { preventDefault(): void }) => event.preventDefault());
  render(shell({ pill: { ...pill, current: true }, onNavigate }));
  const user = userEvent.setup();
  await user.click(screen.getByRole('button', { name: 'Open menu' }));
  const menu = within(screen.getByRole('dialog'));
  const link = menu.getByRole('link', { name: pill.ariaLabel });
  expect(link).toHaveAttribute('aria-current', 'page');
  await user.click(link);
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  await waitFor(() => expect(onNavigate).toHaveBeenCalledWith('/session', expect.anything()));
});

describe('the media bar slot', () => {
  const music = <div role="region" aria-label="Music" />;

  test('wide: under the page, beside the side menu', () => {
    setTestWidth(1280);
    render(shell({ mediaBar: music }));
    const slot = part('media-bar');
    expect(slot).toContainElement(screen.getByRole('region', { name: 'Music' }));
    expect(screen.getByRole('main')).not.toContainElement(slot as HTMLElement);
    expect(part('side')).toBeInTheDocument();
  });

  test('medium: above the tab bar, both shown', () => {
    setTestWidth(700);
    render(shell({ mediaBar: music }));
    const slot = part('media-bar')!;
    expect(slot.nextElementSibling).toBe(part('tabs'));
    expect(screen.getByRole('navigation', { name: 'Main' })).toBeInTheDocument();
  });

  test("phone: in the tab bar's place", () => {
    setTestWidth(390);
    render(shell({ mediaBar: music }));
    expect(part('media-bar')).toContainElement(screen.getByRole('region', { name: 'Music' }));
    expect(screen.queryByRole('navigation', { name: 'Main' })).toBeNull();
  });

  test('without it, nothing of it', () => {
    setTestWidth(390);
    render(shell());
    expect(part('media-bar')).toBeNull();
    expect(screen.getByRole('navigation', { name: 'Main' })).toBeInTheDocument();
  });

  test('the page keeps its state when the bar comes and goes', async () => {
    setTestWidth(1280);
    const { rerender } = render(shell());
    const input = screen.getByRole('textbox', { name: 'draft' });
    await userEvent.type(input, 'abc');
    rerender(shell({ mediaBar: music }));
    expect(screen.getByRole('textbox', { name: 'draft' })).toBe(input);
  });
});
