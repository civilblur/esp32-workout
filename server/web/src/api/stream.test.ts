import { FakeSocket } from '../../test/fakeSocket';
import { openChangesStream } from './stream';

const changes = (changeNo: number) => ({ type: 'changes', change_no: changeNo, server_time_ms: 5000 });

function open() {
  const onChanges = vi.fn();
  const onLive = vi.fn();
  const onSessionEnded = vi.fn();
  const close = openChangesStream(onChanges, { onLive, onSessionEnded });
  return { onChanges, onLive, onSessionEnded, close };
}

beforeEach(() => {
  vi.useFakeTimers();
});

afterEach(() => {
  vi.useRealTimers();
  vi.unstubAllGlobals();
});

test("opens the server's stream on the page's own host, with nothing in the URL", () => {
  open();
  expect(FakeSocket.made.map((s) => s.url)).toEqual([`ws://${location.host}/api/v1/stream`]);
});

test('uses wss on an https page', () => {
  vi.stubGlobal('location', { protocol: 'https:', host: 'gym.example' });
  open();
  expect(FakeSocket.last().url).toBe('wss://gym.example/api/v1/stream');
});

test('gives each changes message, and passes over anything else', () => {
  const { onChanges } = open();
  const socket = FakeSocket.last();
  socket.send(changes(12));
  for (const other of ['not json', 'null', { type: 'ha_status' }, { type: 'changes', change_no: '13' }]) {
    socket.send(other);
  }
  expect(onChanges.mock.calls).toEqual([[{ changeNo: 12, serverTimeMs: 5000 }]]);
});

test('says when it is open and when it is not', () => {
  const { onLive } = open();
  expect(onLive).not.toHaveBeenCalled();
  FakeSocket.last().open();
  expect(onLive).toHaveBeenLastCalledWith(true);
  FakeSocket.last().drop();
  expect(onLive).toHaveBeenLastCalledWith(false);
});

test('reconnects after 1, 2, 4, 8, 16, then every 30 s, and from 1 s again once a message has come', () => {
  open();
  const reconnectsAfter = (ms: number) => {
    const before = FakeSocket.made.length;
    FakeSocket.last().drop();
    vi.advanceTimersByTime(ms - 1);
    expect(FakeSocket.made).toHaveLength(before);
    vi.advanceTimersByTime(1);
    expect(FakeSocket.made).toHaveLength(before + 1);
  };
  for (const ms of [1000, 2000, 4000, 8000, 16_000, 30_000, 30_000]) reconnectsAfter(ms);
  FakeSocket.last().open();
  FakeSocket.last().send(changes(1));
  reconnectsAfter(1000);
  reconnectsAfter(2000);
});

test('a session the server ended (4401) is reported, and not reconnected', () => {
  const { onSessionEnded, onLive } = open();
  FakeSocket.last().open();
  FakeSocket.last().drop(4401);
  vi.advanceTimersByTime(120_000);
  expect(onSessionEnded).toHaveBeenCalledTimes(1);
  expect(onLive).toHaveBeenLastCalledWith(false);
  expect(FakeSocket.made).toHaveLength(1);
});

test('closing it closes the socket, and nothing is heard or reconnected after', () => {
  const { close, onChanges } = open();
  const socket = FakeSocket.last();
  close();
  expect(socket.closed).toBe(true);
  socket.send(changes(2));
  socket.drop();
  vi.advanceTimersByTime(60_000);
  expect(onChanges).not.toHaveBeenCalled();
  expect(FakeSocket.made).toHaveLength(1);
});

test('closing it between two tries stops the next one', () => {
  const { close } = open();
  FakeSocket.last().drop();
  close();
  vi.advanceTimersByTime(60_000);
  expect(FakeSocket.made).toHaveLength(1);
});
