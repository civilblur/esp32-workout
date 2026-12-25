import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { SbListRow } from './SbListRow';

const css = readFileSync(join(import.meta.dirname, 'SbListRow.css'), 'utf8');

test('SbListRow with onClick is a button with its label', async () => {
  const onClick = vi.fn();
  render(<SbListRow label="Deadlifts" description="Back" onClick={onClick} />);
  const row = screen.getByRole('button', { name: /Deadlifts/ });
  expect(row).toHaveAttribute('type', 'button');
  expect(row).toHaveClass('sb-state-layer');
  await userEvent.click(row);
  expect(onClick).toHaveBeenCalledOnce();
});

test('with href it is a link; without either it is static', () => {
  const { container, rerender } = render(<SbListRow label="Settings" href="/settings" ariaLabel="Open settings" />);
  expect(screen.getByRole('link', { name: 'Open settings' })).toHaveAttribute('href', '/settings');
  rerender(<SbListRow label="Settings" ariaLabel="ignored" />);
  const root = container.firstElementChild;
  expect(root?.tagName).toBe('DIV');
  expect(root).not.toHaveClass('sb-state-layer');
  expect(root).not.toHaveAttribute('aria-label');
});

test('chevron and value render', () => {
  const { container } = render(
    <SbListRow label="Push" value="4 exercises" valueTone="accent" badgeLabel="NEXT" chevron start="S" end="E" />,
  );
  expect(screen.getByText('4 exercises')).toHaveClass('text-sb-accent-strong');
  expect(container.querySelector('[data-component="SbIcon"]')).toHaveAttribute('aria-hidden', 'true');
  expect(container.firstElementChild).toHaveTextContent('SPushNEXT4 exercisesE');
});

test('selected row has data-selected', () => {
  const { container, rerender } = render(<SbListRow label="A" selected onClick={() => {}} />);
  expect(container.firstElementChild).toHaveAttribute('data-selected', 'true');
  expect(container.firstElementChild).toHaveAttribute('aria-current', 'true');
  rerender(<SbListRow label="A" onClick={() => {}} />);
  expect(container.firstElementChild).not.toHaveAttribute('data-selected');
  expect(container.firstElementChild).not.toHaveAttribute('aria-current');
});

test('the root takes className, ref and attributes', () => {
  const ref = createRef<HTMLElement>();
  const { container } = render(<SbListRow label="A" className="own" id="r" ref={ref} />);
  expect(container.firstElementChild).toHaveClass('own');
  expect(container.firstElementChild).toHaveAttribute('id', 'r');
  expect(ref.current).toBe(container.firstElementChild);
});

test('a tag is plain accent label text, not an outlined badge', () => {
  const { container } = render(<SbListRow label="Push" badgeLabel="NEXT" />);
  expect(screen.getByText('NEXT')).toHaveClass('text-sb-label-xs', 'text-sb-accent-strong');
  expect(container.querySelector('[data-component="SbBadge"]')).toBeNull();
});

test('truncate cuts label, description and value on one line each', () => {
  const { container, rerender } = render(<SbListRow label="Name" description="Groups" value="Used in" truncate />);
  expect(container.firstElementChild).toHaveAttribute('data-truncate', 'true');
  for (const text of ['Name', 'Groups', 'Used in']) expect(screen.getByText(text)).toHaveClass('truncate', 'min-w-0');
  rerender(<SbListRow label="Name" description="Groups" value="Used in" />);
  expect(container.firstElementChild).not.toHaveAttribute('data-truncate');
  for (const text of ['Name', 'Groups', 'Used in']) expect(screen.getByText(text)).not.toHaveClass('truncate');
});

test('size is lg unless asked: md is the exercise list\'s 16 px label', () => {
  const { container, rerender } = render(<SbListRow label="Name" />);
  expect(container.firstElementChild).toHaveAttribute('data-size', 'lg');
  rerender(<SbListRow label="Name" size="md" />);
  expect(container.firstElementChild).toHaveAttribute('data-size', 'md');
  expect(screen.getByText('Name')).toHaveAttribute('data-part', 'label');
  expect(css).toMatch(/\[data-size="md"\] \[data-part="label"\] \{[^}]*font-size: 1rem;\s*line-height: 22px;/);
});

test('a link row with onClick passes the click event, so a router can keep the page', async () => {
  let prevented = false;
  render(
    <SbListRow
      label="Settings"
      href="/settings"
      onClick={(event) => {
        event.preventDefault();
        prevented = event.defaultPrevented;
      }}
    />,
  );
  await userEvent.click(screen.getByRole('link'));
  expect(prevented).toBe(true);
});

/** The selector of the rule that holds the declaration. */
function selectorOf(declaration: string): string {
  const rules = css.replace(/\/\*[\s\S]*?\*\//g, '').matchAll(/([^{};]+)\{([^{}]*)\}/g);
  const rule = [...rules].find(([, , body]) => body?.includes(declaration));
  return rule?.[1]?.trim() ?? '';
}

test('a list opens with a line: only its first row draws one above', () => {
  const selector = selectorOf('border-top: 1px solid');
  const { container } = render(
    <>
      <div>
        <h2>Devices</h2>
        <SbListRow label="a" />
        <SbListRow label="b" />
        <SbListRow label="c" />
      </div>
      <ul>
        <li>
          <SbListRow label="d" />
        </li>
        <li>
          <SbListRow label="e" />
        </li>
      </ul>
    </>,
  );
  const lined = [...container.querySelectorAll('[data-component="SbListRow"]')].filter((row) => row.matches(selector));
  expect(lined.map((row) => row.textContent)).toEqual(['a', 'd']);
});
