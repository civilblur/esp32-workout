import { act, render, screen, waitFor } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { SbProvider } from '../ds';
import { copy } from './copy';
import { leave, navigate, useRoute } from './router';
import { useLeaveGuard } from './useLeaveGuard';

function Editor({ dirty }: { dirty: boolean }) {
  const { confirm } = useLeaveGuard(dirty);
  return confirm;
}

function App({ dirty = true }: { dirty?: boolean }) {
  const route = useRoute();
  return (
    <SbProvider>
      <output>{route.name}</output>
      {route.name === 'routines' && <Editor dirty={dirty} />}
    </SbProvider>
  );
}

const current = () => screen.getByRole('status').textContent;
const dialog = () => screen.queryByRole('alertdialog', { name: copy.leave.title });

beforeEach(() => history.replaceState(null, '', '/routines'));
afterEach(() => history.replaceState(null, '', '/'));

test('leaving a dirty page asks first', async () => {
  const user = userEvent.setup();
  render(<App />);

  act(() => navigate('/settings'));
  expect(dialog()).toBeInTheDocument();
  await user.click(screen.getByRole('button', { name: 'CANCEL' }));
  expect(dialog()).not.toBeInTheDocument();
  expect(current()).toBe('routines');
  expect(location.pathname).toBe('/routines');

  act(() => navigate('/settings'));
  await user.click(screen.getByRole('button', { name: copy.leave.leave }));
  expect(current()).toBe('settings');
  expect(location.pathname).toBe('/settings');
});

test('a clean page is left at once', () => {
  render(<App dirty={false} />);
  act(() => navigate('/settings'));
  expect(dialog()).not.toBeInTheDocument();
  expect(current()).toBe('settings');
});

test('the browser back button asks too', async () => {
  const user = userEvent.setup();
  history.replaceState(null, '', '/');
  render(<App />);
  act(() => navigate('/routines'));

  act(() => history.back());
  await waitFor(() => expect(dialog()).toBeInTheDocument());
  await waitFor(() => expect(location.pathname).toBe('/routines'));
  expect(current()).toBe('routines');
  await user.click(screen.getByRole('button', { name: 'CANCEL' }));
  expect(current()).toBe('routines');

  act(() => history.back());
  await waitFor(() => expect(dialog()).toBeInTheDocument());
  await waitFor(() => expect(location.pathname).toBe('/routines'));
  await user.click(screen.getByRole('button', { name: copy.leave.leave }));
  await waitFor(() => expect(current()).toBe('dashboard'));
  expect(location.pathname).toBe('/');
});

test('another action that would drop the page asks too', async () => {
  const user = userEvent.setup();
  const action = vi.fn();
  render(<App />);
  act(() => leave(action));
  expect(action).not.toHaveBeenCalled();
  await user.click(screen.getByRole('button', { name: copy.leave.leave }));
  expect(action).toHaveBeenCalledTimes(1);
});

test('a reload or tab close gets the browser prompt only while dirty', () => {
  const unload = () => {
    const event = new Event('beforeunload', { cancelable: true });
    window.dispatchEvent(event);
    return event.defaultPrevented;
  };
  const { rerender, unmount } = render(<App />);
  expect(unload()).toBe(true);
  rerender(<App dirty={false} />);
  expect(unload()).toBe(false);
  rerender(<App />);
  unmount();
  expect(unload()).toBe(false);
});
