/** The settings page over a fake API, for the tests of its right column. */
import { act, render } from '@testing-library/react';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import type { ApiClient } from '../../../api/client';
import type { DeviceRow } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppServicesProvider } from '../../context';
import { SettingsPage } from './SettingsPage';

export const deviceRow = (id: number, name: string, over: Partial<DeviceRow> = {}): DeviceRow => ({
  id,
  name,
  created_at_ms: 0,
  last_seen_ms: null,
  revoked: false,
  ...over,
});

export async function openSettings(
  overrides: Partial<ApiClient> = {},
  { width = 1280, now = () => Date.now() }: { width?: number; now?: () => number } = {},
) {
  setTestWidth(width);
  const api = fakeApi({ accounts: () => Promise.resolve(['alex', 'sam']), ...overrides });
  const replica = new Replica(api);
  await replica.load();
  const view = render(
    <SbProvider>
      <AppServicesProvider api={api} now={now}>
        <ReplicaProvider replica={replica}>
          <SettingsPage username="alex" />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { api, replica, view };
}
