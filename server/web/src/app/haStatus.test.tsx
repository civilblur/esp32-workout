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
const live: { feed?: (s: 'connected' | 'connecting' | 'logged_out') => void; reload?: () => Promise<void> } = {};
function Live() {
  const shared = useSharedHaStatus();
  useEffect(() => {
    live.feed = shared?.setStatus;
    live.reload = shared?.reload;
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

test('a web login over the env login that ends reads the whole status again: the env login is back', async () => {
  let reply = status({ env_login: true });
  const ha = fakeHa({ status: vi.fn(() => Promise.resolve(reply)) });
  render(
    <AppServicesProvider api={fakeApi()} ha={ha}>
      <HaStatusProvider>
        <Live />
        <Shown />
      </HaStatusProvider>
    </AppServicesProvider>,
  );
  await act(async () => {});
  reply = status({ status: 'logged_out', from_env: true, username: 'server' });
  await act(async () => live.feed!('logged_out'));
  expect(ha.status).toHaveBeenCalledTimes(2);
  expect(screen.getByText('logged_out http://192.168.1.20:8123 server')).toBeInTheDocument();
});

test('a live status with no answer yet, or a login coming back, reads the whole status again', async () => {
  let reply = status({ status: 'logged_out', url: null, username: null });
  const ha = fakeHa({ status: vi.fn(() => Promise.resolve(reply)) });
  render(
    <AppServicesProvider api={fakeApi()} ha={ha}>
      <HaStatusProvider>
        <Live />
        <Shown />
      </HaStatusProvider>
    </AppServicesProvider>,
  );
  await act(async () => {});
  expect(screen.getByText('logged_out - -')).toBeInTheDocument();
  reply = status();
  await act(async () => live.feed!('connected'));
  expect(ha.status).toHaveBeenCalledTimes(2);
  expect(screen.getByText('connected http://192.168.1.20:8123 anna')).toBeInTheDocument();
});

test('a live status before the first answer is not dropped: it reads the status', async () => {
  const ha = fakeHa();
  render(
    <AppServicesProvider api={fakeApi()} ha={ha}>
      <HaStatusProvider>
        <Live />
      </HaStatusProvider>
    </AppServicesProvider>,
  );
  await act(async () => {});
  // Nobody has read it: the provider alone does not.
  expect(ha.status).not.toHaveBeenCalled();
  await act(async () => live.feed!('connected'));
  expect(ha.status).toHaveBeenCalledOnce();
});

test('a read already on its way when a live status comes does not land over it', async () => {
  let answer: (reply: ReturnType<typeof status>) => void = () => {};
  const ha = fakeHa({
    status: vi
      .fn()
      .mockResolvedValueOnce(status({ status: 'connecting' }))
      .mockImplementationOnce(() => new Promise((resolve) => (answer = resolve))),
  });
  render(
    <AppServicesProvider api={fakeApi()} ha={ha}>
      <HaStatusProvider>
        <Live />
        <Shown />
      </HaStatusProvider>
    </AppServicesProvider>,
  );
  await act(async () => {});
  expect(screen.getByText('connecting http://192.168.1.20:8123 anna')).toBeInTheDocument();
  // A reload (as after LOG IN) is slow; the live connected comes first, then the reload's older answer.
  let slow: Promise<void> = Promise.resolve();
  act(() => {
    slow = live.reload!();
  });
  act(() => live.feed!('connected'));
  expect(screen.getByText('connected http://192.168.1.20:8123 anna')).toBeInTheDocument();
  await act(async () => {
    answer(status({ status: 'connecting' }));
    await slow;
  });
  expect(screen.getByText('connected http://192.168.1.20:8123 anna')).toBeInTheDocument();
});
