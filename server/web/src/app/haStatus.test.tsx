import { act, render, screen } from '@testing-library/react';
import { useEffect } from 'react';

import { fakeApi } from '../../test/fakeApi';
import { AppServicesProvider } from './context';
import { HaStatusProvider, useHaStatus, useSharedHaStatus } from './haStatus';
import { fakeHa, status } from './pages/settings/renderHa.test-helper';

function Shown() {
  const { reply } = useHaStatus();
  return <p>{reply ? `${reply.status} ${reply.url ?? '-'} ${reply.username ?? '-'}` : 'none'}</p>;
}

/** Stands for 6e-7's `useHaLive`: what it feeds the shared status with. */
const live: { feed?: (s: 'connected' | 'logged_out') => void } = {};
function Live() {
  const shared = useSharedHaStatus();
  useEffect(() => {
    live.feed = shared?.setStatus;
  });
  return null;
}

test("under a provider, a live status fed in reaches every user; logged out drops a typed login's URL and user", async () => {
  render(
    <AppServicesProvider api={fakeApi()} ha={fakeHa()}>
      <HaStatusProvider>
        <Live />
        <Shown />
      </HaStatusProvider>
    </AppServicesProvider>,
  );
  await act(async () => {});
  expect(screen.getByText('connected http://192.168.1.20:8123 anna')).toBeInTheDocument();
  act(() => live.feed!('logged_out'));
  expect(screen.getByText('logged_out - -')).toBeInTheDocument();
});

test('an env login keeps its URL and user when logged out', async () => {
  render(
    <AppServicesProvider api={fakeApi()} ha={fakeHa({ status: () => Promise.resolve(status({ from_env: true })) })}>
      <HaStatusProvider>
        <Live />
        <Shown />
      </HaStatusProvider>
    </AppServicesProvider>,
  );
  await act(async () => {});
  act(() => live.feed!('logged_out'));
  expect(screen.getByText('logged_out http://192.168.1.20:8123 anna')).toBeInTheDocument();
});
