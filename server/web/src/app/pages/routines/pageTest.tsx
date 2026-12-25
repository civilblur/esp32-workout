/** Renders the app at a routines address over the seed, for the routine pages' tests. */
import { act, render } from '@testing-library/react';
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
