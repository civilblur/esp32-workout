/** Renders the app at a routines address over the seed, for the routine pages' tests. */
import { act, fireEvent, render } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { fakeServer } from '../../../../test/fakeServer';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import type { ApiClient } from '../../../api/client';
import { SbProvider } from '../../../ds';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppFrame } from '../../AppFrame';
import { AppServicesProvider } from '../../context';
import { DRAG_ROW } from './rowDrag';

export const idOf = (kind: string, name: string) =>
  seedRecords.find((r) => r.kind === kind && r.data.name === name)!.id;

export async function open(path: string, width = 1280, overrides: Partial<ApiClient> = {}) {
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

const POINTER = { pointerId: 1, isPrimary: true, button: 0 };

/**
 * Presses `handle` with the pointer, its list's rows laid out 64 px apart (jsdom lays nothing out), at `clientY` or
 * the middle of its row; then moves, lets go or cancels by `dy` from there.
 */
export function grab(handle: HTMLElement, clientY?: number) {
  const row = handle.closest<HTMLElement>(`[${DRAG_ROW}]`)!;
  const rows = [...row.parentElement!.children].filter((each): each is HTMLElement => each.hasAttribute(DRAG_ROW));
  rows.forEach((each, i) => {
    each.getBoundingClientRect = () => DOMRect.fromRect({ x: 0, y: i * 64, width: 600, height: 64 });
  });
  const y = clientY ?? rows.indexOf(row) * 64 + 32;
  fireEvent.pointerDown(handle, { ...POINTER, clientY: y });
  return {
    row,
    rows,
    move: (dy: number) => fireEvent.pointerMove(window, { ...POINTER, clientY: y + dy }),
    up: (dy: number) => fireEvent.pointerUp(window, { ...POINTER, clientY: y + dy }),
    cancel: () => fireEvent.pointerCancel(window, POINTER),
  };
}

/** Drags `handle`'s row by `dy` and lets go, or presses Escape first when `escape`. */
export function dragBy(handle: HTMLElement, dy: number, { escape = false } = {}) {
  const drag = grab(handle);
  drag.move(dy / 2);
  drag.move(dy);
  const lifted = drag.row.getAttribute('data-drag');
  const shown = drag.row.style.transform;
  if (escape) fireEvent.keyDown(window, { key: 'Escape' });
  drag.up(dy);
  return { lifted, shown };
}
