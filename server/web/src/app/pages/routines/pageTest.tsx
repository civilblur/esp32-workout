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

/**
 * Drags `handle`'s row by `dy` with the pointer, its list's rows laid out 64 px apart (jsdom lays nothing out), and
 * lets go, or presses Escape first when `escape`.
 */
export function dragBy(handle: HTMLElement, dy: number, { escape = false } = {}) {
  const row = handle.closest<HTMLElement>('[data-drag-row]')!;
  const rows = [...row.parentElement!.children].filter((each) => each.hasAttribute('data-drag-row'));
  rows.forEach((each, i) => {
    each.getBoundingClientRect = () => DOMRect.fromRect({ x: 0, y: i * 64, width: 600, height: 64 });
  });
  const y = rows.indexOf(row) * 64 + 32;
  const pointer = { pointerId: 1, isPrimary: true, button: 0 };
  fireEvent.pointerDown(handle, { ...pointer, clientY: y });
  fireEvent.pointerMove(window, { ...pointer, clientY: y + dy / 2 });
  fireEvent.pointerMove(window, { ...pointer, clientY: y + dy });
  const lifted = row.getAttribute('data-drag');
  const shown = row.style.transform;
  if (escape) fireEvent.keyDown(window, { key: 'Escape' });
  fireEvent.pointerUp(window, { ...pointer, clientY: y + dy });
  return { lifted, shown };
}
