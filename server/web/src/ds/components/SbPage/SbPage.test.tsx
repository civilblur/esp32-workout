import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { setPrefersMotion, setTestWidth } from '../../../../test/setup';
import { delayValues, durationValues } from '../../tokens/values';
import { SbButton } from '../SbButton';
import { SbCard } from '../SbCard';
import { SbPillContext } from '../../foundation/pill';
import { SbScroll } from '../SbScroll';
import { SbPage, type SbPageProps } from './SbPage';

const back = { label: 'ROUTINES', href: '/routines' };

function page(props: Partial<SbPageProps> = {}) {
  return (
    <SbPage title="Routine B" actions={<SbButton label="SAVE" />} {...props}>
      <input aria-label="draft" />
    </SbPage>
  );
}

const part = (name: string) => document.querySelector<HTMLElement>(`[data-part="${name}"]`);
const heading = () => screen.getByRole('heading', { level: 1, name: 'Routine B' });

test('wide draws the header row: breadcrumb, title, status and actions', () => {
  render(page({ breadcrumb: back, back, status: 'Unsaved changes' }));
  const header = part('header')!;
  expect(within(header).getByRole('link', { name: 'ROUTINES' })).toHaveAttribute('href', '/routines');
  expect(header).toHaveTextContent('ROUTINES /');
  expect(screen.getAllByRole('link')).toHaveLength(1);
  expect(header).toContainElement(heading());
  expect(heading()).toHaveAttribute('data-variant', 'headline');
  expect(within(header).getByRole('button', { name: 'SAVE' })).toBeInTheDocument();
  expect(part('bar')).toBeNull();
});

test('status text sits beside the actions', () => {
  render(page({ status: 'Unsaved changes' }));
  const status = screen.getByRole('status');
  expect(status).toHaveTextContent('Unsaved changes');
  expect(status).toHaveClass('text-sb-description');
  expect(status.parentElement).toBe(screen.getByRole('button').parentElement);
});

test.each([1280, 390])('the status region is there before there is a status (%i px)', (width) => {
  setTestWidth(width);
  const { rerender } = render(page());
  const status = screen.getByRole('status');
  expect(status).toBeEmptyDOMElement();
  rerender(page({ status: 'Saved' }));
  expect(screen.getByRole('status')).toBe(status);
});

test.each([390, 700])('%i px draws the top bar with the title', (width) => {
  setTestWidth(width);
  render(page({ breadcrumb: back }));
  const bar = part('bar')!;
  expect(bar).toContainElement(heading());
  expect(heading()).toHaveAttribute('data-variant', 'title');
  expect(within(bar).getByRole('button', { name: 'SAVE' })).toBeInTheDocument();
  expect(part('header')).toBeNull();
  expect(screen.queryByRole('link')).toBeNull();
});

test('phone page shows the back link instead of the title', () => {
  setTestWidth(390);
  render(page({ back }));
  expect(within(part('bar')!).getByRole('link', { name: 'ROUTINES' })).toHaveAttribute('href', '/routines');
  expect(heading()).toHaveClass('sr-only');
});

test("titlePlacement 'bar' also centres the title, with the status under the bar", () => {
  setTestWidth(390);
  render(page({ back, titlePlacement: 'bar', status: 'Unsaved changes' }));
  expect(part('bar')).toContainElement(heading());
  expect(heading()).not.toHaveClass('sr-only');
  expect(part('bar')).toHaveAttribute('data-title-placement', 'bar');
  expect(part('body')).toContainElement(screen.getByRole('status'));
});

test("titlePlacement 'body' puts the headline over the content", () => {
  setTestWidth(390);
  render(page({ back, titlePlacement: 'body' }));
  expect(part('body')).toContainElement(heading());
  expect(heading()).toHaveAttribute('data-variant', 'headline');
  expect(screen.getAllByRole('heading')).toHaveLength(1);
});

// A card's header has the same part name: the page's line under its header must not reach it.
test("the header's styles stay off a card's header inside the page", () => {
  const { container } = render(
    <SbPage title="Routine B">
      <SbCard title="Handles">body</SbCard>
    </SbPage>,
  );
  const css = readFileSync(join(import.meta.dirname, 'SbPage.css'), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '');
  const selectors = [...css.matchAll(/([^{}]+)\{/g)]
    .map(([, selector]) => selector!.trim())
    .filter((selector) => selector.startsWith('[data-component="SbPage"]'));
  const card = container.querySelector('[data-component="SbCard"]')!;
  for (const element of card.querySelectorAll('*')) {
    expect(selectors.filter((selector) => element.matches(selector))).toEqual([]);
  }
  const header = container.querySelector('[data-part="header"]')!;
  expect(selectors.some((selector) => header.matches(selector))).toBe(true);
});

test('the content keeps its state across widths', async () => {
  render(page({ back }));
  const input = screen.getByRole('textbox');
  await userEvent.type(input, 'abc');
  setTestWidth(390);
  expect(screen.getByRole('textbox')).toBe(input);
  expect(input).toHaveValue('abc');
});

test('it takes className, ref and attributes', () => {
  const ref = createRef<HTMLDivElement>();
  render(page({ ref, className: 'own', id: 'p' }));
  expect(ref.current).toHaveAttribute('data-component', 'SbPage');
  expect(ref.current).toHaveClass('own');
  expect(ref.current).toHaveAttribute('id', 'p');
  expect(ref.current).toHaveAttribute('data-width', 'wide');
});

test('the sizes are the mockups', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbPage.css'), 'utf8');
  for (const rule of [
    'height: 56px;',
    'padding: var(--sb-space-lg) var(--sb-space-xl) var(--sb-space-xl);',
    'padding: var(--sb-space-md) var(--sb-space-md) var(--sb-space-lg);',
    'position: sticky;',
  ]) {
    expect(css).toContain(rule);
  }
});

// A rule inside `@layer components` loses to the type utility on the same element.
test("the bar title's lettering beats its type utility", () => {
  const unlayered = readFileSync(join(import.meta.dirname, 'SbPage.css'), 'utf8').split(/^}$/m).slice(1).join();
  expect(unlayered).toContain('letter-spacing: 0.04em;');
  expect(unlayered).toContain('text-transform: uppercase;');
});

const media = <svg role="img" aria-label="muscles" />;
const range = '28 Sep to 23 Dec 2026';

test('wide draws the media before the title block, and the description under the title', () => {
  render(page({ media, description: range, breadcrumb: back }));
  const slot = part('media')!;
  expect(within(slot).getByRole('img', { name: 'muscles' })).toBeInTheDocument();
  expect(part('heading')!.firstElementChild).toBe(slot);
  const description = screen.getByText(range);
  expect(description).toHaveClass('text-sb-description', 'tabular-nums');
  expect(heading().nextElementSibling).toBe(description);
  expect(part('titles')).toContainElement(description);
});

test("titlePlacement 'body' draws the media at the end of the headline's row", () => {
  setTestWidth(390);
  render(page({ media, description: range, back, titlePlacement: 'body' }));
  const row = part('headline')!;
  expect(part('body')).toContainElement(row);
  expect(row).toContainElement(heading());
  expect(row.lastElementChild).toBe(part('media'));
  expect(heading().nextElementSibling).toBe(screen.getByText(range));
  expect(heading()).not.toHaveClass('truncate');
});

test.each(['hidden', 'bar'] as const)("a title placed '%s' has no media or description with it", (titlePlacement) => {
  setTestWidth(390);
  render(page({ media, description: range, back, titlePlacement }));
  expect(screen.queryByRole('img')).toBeNull();
  expect(screen.queryByText(range)).toBeNull();
});

test.each([390, 700])("bodyPx 'none' runs the body edge to edge at %i px", (width) => {
  setTestWidth(width);
  render(page({ bodyPx: 'none' }));
  expect(part('body')).toHaveClass('px-0');
});

test('titleLabel stands over a row-sized title, wide and in the top bar after the back link', () => {
  const props = { titleLabel: 'IN PROGRESS', titleLabelTone: 'accent' as const, back: { ...back, ariaLabel: 'Back' } };
  const { rerender } = render(page(props));
  const label = screen.getByText('IN PROGRESS');
  expect(part('header')).toContainElement(label);
  expect(label).toHaveClass('text-sb-accent-strong');
  expect(label.compareDocumentPosition(heading()) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  expect(heading()).toHaveAttribute('data-variant', 'title');
  setTestWidth(390);
  rerender(page(props));
  const bar = part('bar')!;
  expect(within(bar).getByRole('link', { name: 'Back' })).toHaveTextContent('ROUTINES');
  expect(within(bar).getByText('IN PROGRESS')).toBeInTheDocument();
  expect(bar).toContainElement(heading());
  expect(heading()).not.toHaveClass('sr-only');
  expect(heading()).toHaveClass('truncate');
  expect(screen.getAllByRole('heading', { level: 1 })).toHaveLength(1);
});

test("height 'full' and bodyPy: a page as high as its scroller, its content against the bar", () => {
  setTestWidth(390);
  const { container, rerender } = render(page({ height: 'full', bodyPy: 'none' }));
  expect(container.firstElementChild).toHaveAttribute('data-height', 'full');
  expect(part('body')).toHaveClass('py-0');
  rerender(page());
  expect(container.firstElementChild).toHaveAttribute('data-height', 'auto');
});

test('bodyPx leaves the wide page alone, and is unset by default', () => {
  const { rerender } = render(page({ bodyPx: 'none' }));
  expect(part('body')).not.toHaveClass('px-0');
  setTestWidth(390);
  rerender(page());
  expect(part('body')).not.toHaveAttribute('class');
});

describe('motion', () => {
  afterEach(() => vi.useRealTimers());

  test('with motion the page enters once, for its staggered sections', () => {
    vi.useFakeTimers();
    setPrefersMotion(true);
    const { container, rerender } = render(page());
    const root = container.querySelector('[data-component="SbPage"]')!;
    expect(root).toHaveAttribute('data-entering');
    act(() => vi.advanceTimersByTime(7 * delayValues.stagger + durationValues.medium));
    expect(root).not.toHaveAttribute('data-entering');
    rerender(page({ status: 'Unsaved changes' }));
    expect(root).not.toHaveAttribute('data-entering');
  });

  test('without motion it never enters', () => {
    const { container } = render(page());
    expect(container.querySelector('[data-component="SbPage"]')).not.toHaveAttribute('data-entering');
  });
});

test("wide, the sticky header's height is its scroller's scroll padding, so a focused control stops below it", () => {
  const { unmount } = render(<SbScroll>{page()}</SbScroll>);
  const scroller = document.querySelector<HTMLElement>('[data-component="SbScroll"]')!;
  expect(scroller.style.getPropertyValue('--sb-page-header-size')).toMatch(/^\d+px$/);
  const shell = readFileSync(join(__dirname, '../SbAppShell/SbAppShell.css'), 'utf8');
  expect(shell).toMatch(/\[data-width="wide"\] > \[data-part="content"\] > \[data-component="SbScroll"\] \{\s*scroll-padding-block-start: var\(--sb-page-header-size, 0px\);/);
  unmount();
  expect(scroller.style.getPropertyValue('--sb-page-header-size')).toBe('');
});

test('a long name in the pill is cut before its last dot: the variant is always whole', () => {
  setTestWidth(390);
  const label = 'A very long routine name ·\u00a0B1';
  render(
    <SbPillContext value={{ label, ariaLabel: 'Running session' }}>
      <SbPage title="Stats">body</SbPage>
    </SbPillContext>,
  );
  const words = part('pill-words')!;
  const [name, variant] = Array.from(words.children);
  expect(words.textContent).toBe(label);
  expect(name).toHaveClass('truncate');
  expect(variant).not.toHaveClass('truncate');
  expect(variant).toHaveClass('flex-none');
  expect(variant!.textContent).toBe(' ·\u00a0B1');
});

test("wide, height 'full' leaves the body's foot open: panes inside it run to the window's bottom edge", () => {
  const css = readFileSync(join(import.meta.dirname, 'SbPage.css'), 'utf8');
  expect(css).toMatch(
    /\[data-component="SbPage"\]\[data-height="full"\]\[data-width="wide"\] > \[data-part="body"\] \{\s+padding-bottom: 0;/,
  );
});

test('labelHidden: the back link is the chevron alone, a 44 px square named by ariaLabel', () => {
  setTestWidth(390);
  render(page({ back: { label: 'HOME', href: '/', ariaLabel: 'Home. The session keeps running', labelHidden: true } }));
  const link = within(part('bar')!).getByRole('link', { name: 'Home. The session keeps running' });
  expect(link).toHaveAttribute('href', '/');
  expect(link).toHaveAttribute('data-label-hidden');
  expect(link).not.toHaveTextContent('HOME');
  expect(link.querySelector('svg')).toBeInTheDocument();
  const css = readFileSync(join(import.meta.dirname, 'SbPage.css'), 'utf8');
  expect(css).toMatch(/\[data-part="back"\]\[data-label-hidden\]\s*\{[^}]*width: 44px;[^}]*height: 44px;/);
});
