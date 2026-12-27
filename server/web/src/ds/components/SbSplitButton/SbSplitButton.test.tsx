import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { SbSplitButton } from './SbSplitButton';

function setup(props: Partial<Parameters<typeof SbSplitButton>[0]> = {}) {
  const onClick = vi.fn();
  const onUndo = vi.fn();
  render(
    <>
      <SbSplitButton
        label="LOG SET 2"
        onClick={onClick}
        menuLabel="More for this set"
        menu={
          <button type="button" role="menuitem" onClick={onUndo}>
            UNDO SET 1
          </button>
        }
        {...props}
      />
      <p>Outside</p>
    </>,
  );
  const trigger = screen.getByRole('button', { name: 'More for this set' });
  return { onClick, onUndo, trigger, user: userEvent.setup() };
}

test('the main part does the main action', async () => {
  const { onClick, user } = setup();
  await user.click(screen.getByRole('button', { name: 'LOG SET 2' }));
  expect(onClick).toHaveBeenCalledTimes(1);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
});

test('the chevron opens the menu above it, and a second tap closes it', async () => {
  const { trigger, user } = setup();
  expect(trigger).toHaveAttribute('aria-haspopup', 'menu');
  expect(trigger).toHaveAttribute('aria-expanded', 'false');
  await user.click(trigger);
  const menu = screen.getByRole('menu', { name: 'More for this set' });
  expect(trigger).toHaveAttribute('aria-expanded', 'true');
  expect(trigger).toHaveAttribute('aria-controls', menu.id);
  // Above the bar: first in the document's order, so the bar stays where it is.
  expect(menu.compareDocumentPosition(trigger) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  expect(screen.getByRole('menuitem')).toHaveFocus();
  await user.click(trigger);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
});

test('an item runs and closes the menu', async () => {
  const { onUndo, trigger, user } = setup();
  await user.click(trigger);
  await user.click(screen.getByRole('menuitem', { name: 'UNDO SET 1' }));
  expect(onUndo).toHaveBeenCalledTimes(1);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
});

test('an unavailable item takes the focus, does nothing and leaves the menu open', async () => {
  const onUndo = vi.fn();
  const { trigger, user } = setup({
    menu: (
      <button type="button" role="menuitem" aria-disabled="true" onClick={onUndo}>
        UNDO SET
      </button>
    ),
  });
  await user.click(trigger);
  const item = screen.getByRole('menuitem', { name: 'UNDO SET' });
  expect(item).toHaveFocus();
  await user.click(item);
  expect(screen.getByRole('menu')).toBeInTheDocument();
});

test('Escape closes it and gives the focus back to the chevron', async () => {
  const { trigger, user } = setup();
  await user.click(trigger);
  await user.keyboard('{Escape}');
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
  expect(trigger).toHaveFocus();
});

test('a tap outside closes it', async () => {
  const { trigger, user } = setup();
  await user.click(trigger);
  await user.click(screen.getByText('Outside'));
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
});

test('the arrow keys move between the items', async () => {
  const onClick = vi.fn();
  render(
    <SbSplitButton
      label="LOG SET 2"
      onClick={onClick}
      menuLabel="More"
      menu={['A', 'B'].map((name) => (
        <button key={name} type="button" role="menuitem">
          {name}
        </button>
      ))}
    />,
  );
  const user = userEvent.setup();
  await user.click(screen.getByRole('button', { name: 'More' }));
  await user.keyboard('{ArrowDown}');
  expect(screen.getByRole('menuitem', { name: 'B' })).toHaveFocus();
  await user.keyboard('{ArrowDown}');
  expect(screen.getByRole('menuitem', { name: 'A' })).toHaveFocus();
  await user.keyboard('{ArrowUp}');
  expect(screen.getByRole('menuitem', { name: 'B' })).toHaveFocus();
});

test('menuDisabled keeps the menu shut; disabled turns the main part off', async () => {
  const { onClick, trigger, user } = setup({ menuDisabled: true, disabled: true });
  expect(trigger).toHaveAttribute('aria-disabled', 'true');
  await user.click(trigger);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
  const main = screen.getByRole('button', { name: 'LOG SET 2' });
  expect(main).toBeDisabled();
  await user.click(main);
  expect(onClick).not.toHaveBeenCalled();
});

test('an open menu closes when it is turned off', async () => {
  const onClick = vi.fn();
  const menu = <button type="button" role="menuitem">UNDO</button>;
  const { rerender } = render(<SbSplitButton label="LOG" onClick={onClick} menuLabel="More" menu={menu} />);
  await userEvent.click(screen.getByRole('button', { name: 'More' }));
  expect(screen.getByRole('menu')).toBeInTheDocument();
  rerender(<SbSplitButton label="LOG" onClick={onClick} menuLabel="More" menu={menu} menuDisabled />);
  expect(screen.queryByRole('menu')).not.toBeInTheDocument();
});

test('className and ref reach the root', () => {
  const ref = createRef<HTMLDivElement>();
  render(<SbSplitButton label="LOG" onClick={() => {}} menuLabel="More" menu={null} className="own" ref={ref} />);
  expect(ref.current).toHaveAttribute('data-component', 'SbSplitButton');
  expect(ref.current).toHaveClass('own');
});

afterEach(() => vi.restoreAllMocks());

test('coverFrom: a row the menu would cut is covered up to its top; one out of its way is left', async () => {
  const row = document.createElement('div');
  let rows = { top: 100, bottom: 160 };
  vi.spyOn(Element.prototype, 'getBoundingClientRect').mockImplementation(function (this: Element) {
    if (this === row) return rows as DOMRect;
    // The bar's top is at 184; the menu by itself would start at 122.
    return { top: this.getAttribute('role') === 'menu' ? 122 : 184 } as DOMRect;
  });
  const { trigger, user } = setup({ coverFrom: () => row });
  await user.click(trigger);
  const menu = screen.getByRole('menu');
  expect(menu).toHaveAttribute('data-cover');
  expect(menu.style.getPropertyValue('--sb-split-cover')).toBe('84px');
  await user.click(trigger);
  rows = { top: 20, bottom: 80 };
  await user.click(trigger);
  expect(screen.getByRole('menu').style.getPropertyValue('--sb-split-cover')).toBe('');
});
