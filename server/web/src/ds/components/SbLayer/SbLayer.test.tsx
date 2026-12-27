import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { act, fireEvent, render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { StrictMode, useState } from 'react';
import { SbWidthProvider } from '../../foundation/width';
import { setPrefersMotion, setTestWidth } from '../../../../test/setup';
import { durationValues } from '../../tokens/values';
import { SbLayer } from './SbLayer';

function Opener({ onClose }: { onClose?: () => void }) {
  const [open, setOpen] = useState(false);
  return (
    <>
      <button type="button" onClick={() => setOpen(true)}>
        open
      </button>
      <SbLayer
        open={open}
        title="Pair a device"
        onClose={() => {
          setOpen(false);
          onClose?.();
        }}
      >
        <input aria-label="name" />
      </SbLayer>
    </>
  );
}

afterEach(() => vi.restoreAllMocks());

test('layer opens modal and closes by ×', async () => {
  const showModal = vi.spyOn(HTMLDialogElement.prototype, 'showModal');
  const onClose = vi.fn();
  render(<Opener onClose={onClose} />);
  expect(screen.queryByRole('dialog')).toBeNull();
  await userEvent.click(screen.getByRole('button', { name: 'open' }));
  expect(showModal).toHaveBeenCalled();
  const dialog = screen.getByRole('dialog', { name: 'Pair a device' });
  expect(dialog).toHaveAttribute('aria-modal', 'true');
  await userEvent.click(screen.getByRole('button', { name: 'Close' }));
  expect(onClose).toHaveBeenCalledTimes(1);
  expect(screen.queryByRole('dialog')).toBeNull();
});

test('takes the focus, and gives it back to the opener', async () => {
  render(
    <StrictMode>
      <Opener />
    </StrictMode>,
  );
  const opener = screen.getByRole('button', { name: 'open' });
  await userEvent.click(opener);
  expect(screen.getByRole('button', { name: 'Close' })).toHaveFocus();
  await userEvent.keyboard('{Escape}');
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(opener).toHaveFocus();
});

test('Escape, the browser cancel and a native close each ask to close; a click outside does not', async () => {
  const onClose = vi.fn();
  render(
    <SbLayer open title="Look" onClose={onClose}>
      body
    </SbLayer>,
  );
  const dialog = screen.getByRole<HTMLDialogElement>('dialog');
  await userEvent.keyboard('{Escape}');
  expect(onClose).toHaveBeenCalledTimes(1);
  await userEvent.click(dialog); // the scrim around the box
  expect(onClose).toHaveBeenCalledTimes(1);
  const cancel = new Event('cancel', { cancelable: true });
  fireEvent(dialog, cancel);
  expect(cancel.defaultPrevented).toBe(true); // `open` decides, not the browser
  expect(onClose).toHaveBeenCalledTimes(2);
  act(() => dialog.close());
  expect(onClose).toHaveBeenCalledTimes(3);
});

test('a layer inside a layer: Escape closes the inner one only', async () => {
  const outer = vi.fn();
  const inner = vi.fn();
  render(
    <SbLayer open title="Outer" onClose={outer}>
      <SbLayer open title="Inner" onClose={inner}>
        <input aria-label="name" />
      </SbLayer>
    </SbLayer>,
  );
  await userEvent.click(screen.getByRole('textbox'));
  await userEvent.keyboard('{Escape}');
  expect(inner).toHaveBeenCalledTimes(1);
  expect(outer).not.toHaveBeenCalled();
});

test('the body scrolls, the footer does not', () => {
  render(
    <SbLayer open title="Look" onClose={() => {}} footer={<span>foot</span>}>
      body
    </SbLayer>,
  );
  expect(screen.getByText('body').closest('[data-component="SbScroll"]')).not.toBeNull();
  expect(screen.getByText('foot').closest('[data-component="SbScroll"]')).toBeNull();
});

test('framed with the cut corner, and the whole screen on a phone', () => {
  render(
    <SbWidthProvider>
      <SbLayer open title="Look" onClose={() => {}}>
        body
      </SbLayer>
    </SbWidthProvider>,
  );
  const dialog = screen.getByRole('dialog');
  const surface = () => dialog.querySelector('[data-component="SbSurface"]');
  expect(dialog).not.toHaveAttribute('data-phone');
  expect(surface()).toHaveAttribute('data-cut', 'true');
  setTestWidth(390);
  expect(dialog).toHaveAttribute('data-phone', 'true');
  expect(surface()).not.toHaveAttribute('data-cut');
  expect(surface()).not.toHaveAttribute('data-outline');
});

test('the page behind does not scroll', () => {
  const modal = readFileSync(join(import.meta.dirname, '../../foundation/modal.css'), 'utf8');
  expect(modal).toMatch(/html:has\(dialog\.sb-modal\[open\]\) \{\s+overflow: hidden;/);
  expect(modal).toContain('overscroll-behavior: contain;');
});

test('with motion a closed layer fades out as a copy: the focus is back and the copy takes no input', async () => {
  vi.useFakeTimers({ shouldAdvanceTime: true });
  setPrefersMotion(true);
  render(<Opener />);
  const opener = screen.getByRole('button', { name: 'open' });
  await userEvent.click(opener);
  fireEvent.keyDown(document.querySelector('dialog')!, { key: 'Escape' });
  // The layer is gone; its copy fades out, closed, out of reach.
  const ghost = document.querySelector('dialog')!;
  expect(ghost).toHaveAttribute('data-leaving');
  expect(ghost.open).toBe(false);
  expect(ghost.inert).toBe(true);
  expect(screen.queryByRole('dialog')).toBeNull();
  expect(opener).toHaveFocus();
  act(() => vi.advanceTimersByTime(durationValues.short));
  expect(document.querySelector('dialog')).toBeNull();
  vi.useRealTimers();
});

test('a panel at an edge closes on a press on the scrim beside it, not on one inside it', async () => {
  const onClose = vi.fn();
  render(
    <SbLayer open side="end" title="Shoulder press" onClose={onClose}>
      <p>inside</p>
    </SbLayer>,
  );
  const dialog = screen.getByRole('dialog', { name: 'Shoulder press' });
  expect(dialog).toHaveAttribute('data-side', 'end');
  await userEvent.click(screen.getByText('inside'));
  expect(onClose).not.toHaveBeenCalled();
  fireEvent.pointerDown(dialog);
  fireEvent.click(dialog);
  expect(onClose).toHaveBeenCalledTimes(1);
});

test('a text selection dragged out of a panel onto the scrim does not close it', () => {
  const onClose = vi.fn();
  render(
    <SbLayer open side="end" title="Shoulder press" onClose={onClose}>
      <textarea aria-label="steps" defaultValue="Sit tall" />
    </SbLayer>,
  );
  const dialog = screen.getByRole('dialog', { name: 'Shoulder press' });
  // Pressed in the panel, let go on the scrim: the click goes to their common ancestor, the dialog.
  fireEvent.pointerDown(screen.getByRole('textbox', { name: 'steps' }));
  fireEvent.pointerUp(dialog);
  fireEvent.click(dialog);
  expect(onClose).not.toHaveBeenCalled();
  // And a press on the scrim after it still closes.
  fireEvent.pointerDown(dialog);
  fireEvent.pointerUp(dialog);
  fireEvent.click(dialog);
  expect(onClose).toHaveBeenCalledTimes(1);
});

test("a leaving copy placed in an open layer fades as a scrim; the layer's own grow-in rule does not take it", () => {
  const modal = readFileSync(join(import.meta.dirname, '../../foundation/modal.css'), 'utf8');
  expect(modal).toContain('dialog.sb-modal[open]:not([data-phone]) > :not([data-leaving]) {');
  expect(modal).not.toMatch(/dialog\.sb-modal\[open\]:not\(\[data-phone\]\) > \* \{/);
});

test('the page header and the phone bar are drawn over a chart tooltip (z-index 2 over 1)', () => {
  const page = readFileSync(join(import.meta.dirname, '../SbPage/SbPage.css'), 'utf8');
  const chart = readFileSync(join(import.meta.dirname, '../../foundation/chart/chart.css'), 'utf8');
  expect(page.match(/position: sticky;\s+top: 0;\s+(?:\/\*[^*]*\*\/\s+)?z-index: (\d)/g)?.map((rule) => rule.slice(-1))).toEqual(['2', '2']);
  expect(chart).toMatch(/\.sb-chart-tooltip \{[^}]*z-index: 1;/);
});

test('a passed aria-label names the dialog and closeLabel names ×; without them the title and "Close"', () => {
  const { rerender } = render(<SbLayer open title="HOW TO" onClose={() => {}} />);
  expect(screen.getByRole('dialog', { name: 'HOW TO' })).toBeInTheDocument();
  expect(screen.getByRole('button', { name: 'Close' })).toBeInTheDocument();
  rerender(<SbLayer open title="HOW TO" aria-label="How to do it" closeLabel="Close how to" onClose={() => {}} />);
  expect(screen.getByRole('dialog', { name: 'How to do it' })).toBeInTheDocument();
  expect(screen.getByRole('button', { name: 'Close how to' })).toBeInTheDocument();
});
