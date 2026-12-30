import { FakeSocket } from '../../test/fakeSocket';
import { openChangesStream } from './stream';

const changes = (changeNo: number) => ({
  type: 'changes',
  change_no: changeNo,
  server_time_ms: 5000,
});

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

test("opens the server's stream on the page's own host, asking for the live session state", () => {
  open();
  expect(FakeSocket.made.map((s) => s.url)).toEqual([`ws://${location.host}/api/v1/stream?live=1`]);
});

test('the stream asks for live and parses a live message', () => {
  const onLiveState = vi.fn();
  openChangesStream(vi.fn(), { onLiveState });
  const socket = FakeSocket.last();
  expect(socket.url).toMatch(/\?live=1$/);
  const session = {
    id: '5'.repeat(32),
    twins: ['6'.repeat(32)],
    routine_id: 'a'.repeat(32),
    variant: 2,
    started_at_ms: 1000,
    ends_at_ms: 7_201_000,
    last_set: {
      id: '7'.repeat(32),
      exercise_id: 'e'.repeat(32),
      logged_at_ms: 1000,
    },
    rest: { set_id: '7'.repeat(32), ends_at_ms: 91_000, total_ms: 90_000 },
    next: { exercise_id: 'e'.repeat(32), set_no: 2 },
  };
  socket.send({
    type: 'live',
    db_id: 'd'.repeat(32),
    change_no: 26,
    server_time_ms: 5000,
    session,
  });
  socket.send({
    type: 'live',
    db_id: 'd'.repeat(32),
    change_no: 27,
    server_time_ms: 5000,
    session: null,
  });
  // Anything malformed is passed over.
  socket.send({
    type: 'live',
    db_id: 'd'.repeat(32),
    change_no: '28',
    session: null,
  });
  socket.send({
    type: 'live',
    db_id: 'd'.repeat(32),
    change_no: 29,
    session: { ...session, last_set: null },
  });
  socket.send({
    type: 'live',
    db_id: 'd'.repeat(32),
    change_no: 30,
    session: { ...session, twins: 'x' },
  });
  expect(onLiveState.mock.calls).toEqual([
    [
      {
        dbId: 'd'.repeat(32),
        changeNo: 26,
        session: {
          id: '5'.repeat(32),
          twins: ['6'.repeat(32)],
          routineId: 'a'.repeat(32),
          variant: 2,
          startedAtMs: 1000,
          endsAtMs: 7_201_000,
          lastSet: {
            id: '7'.repeat(32),
            exerciseId: 'e'.repeat(32),
            loggedAtMs: 1000,
          },
          rest: { setId: '7'.repeat(32), endsAtMs: 91_000, totalMs: 90_000 },
          next: { exerciseId: 'e'.repeat(32), setNo: 2 },
        },
      },
    ],
    [{ dbId: 'd'.repeat(32), changeNo: 27, session: null }],
  ]);
});

test('uses wss on an https page', () => {
  vi.stubGlobal('location', { protocol: 'https:', host: 'gym.example' });
  open();
  expect(FakeSocket.last().url).toBe('wss://gym.example/api/v1/stream?live=1');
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
  // Ended by itself: the app asks the server at once (F18).
  FakeSocket.last().drop();
  expect(onLive).toHaveBeenLastCalledWith(false, true);
});

test('reopen opens it anew at once, saying it is down without calling that an end', () => {
  const { onLive, close } = open();
  const first = FakeSocket.last();
  first.open();
  close.reopen();
  expect(first.closed).toBe(true);
  expect(FakeSocket.made).toHaveLength(2);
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
  expect(onLive).toHaveBeenLastCalledWith(false, false);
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

describe("Home Assistant's frames (web streams only)", () => {
  const state = {
    type: 'ha_state',
    entity_id: 'media_player.living_room',
    state: 'playing',
    attributes: {
      media_title: 'Midnight City',
      media_artist: 'M83',
      volume_level: 0.45,
    },
  };

  test('gives ha_status and ha_state to onHa, and not to onChanges', () => {
    const onChanges = vi.fn();
    const onHa = vi.fn();
    openChangesStream(onChanges, { onHa });
    const socket = FakeSocket.last();
    socket.send({ type: 'ha_status', status: 'connected' });
    socket.send(state);
    expect(onHa.mock.calls).toEqual([
      [{ type: 'ha_status', status: 'connected' }],
      [
        {
          type: 'ha_state',
          entityId: 'media_player.living_room',
          state: 'playing',
          attributes: {
            media_title: 'Midnight City',
            media_artist: 'M83',
            volume_level: 0.45,
          },
        },
      ],
    ]);
    expect(onChanges).not.toHaveBeenCalled();
  });

  test('passes over a frame that is not one', () => {
    const onHa = vi.fn();
    openChangesStream(vi.fn(), { onHa });
    const socket = FakeSocket.last();
    for (const bad of [
      { type: 'ha_status' },
      { type: 'ha_status', status: 'asleep' },
      { type: 'ha_state', state: 'playing', attributes: {} },
      {
        type: 'ha_state',
        entity_id: 'media_player.x',
        state: 'playing',
        attributes: null,
      },
      {
        type: 'ha_state',
        entity_id: 'media_player.x',
        state: 3,
        attributes: {},
      },
    ]) {
      socket.send(bad);
    }
    expect(onHa).not.toHaveBeenCalled();
  });

  test('a frame counts as heard: the next try waits 1 s again', () => {
    openChangesStream(vi.fn(), { onHa: vi.fn() });
    FakeSocket.last().drop();
    vi.advanceTimersByTime(1000);
    FakeSocket.last().drop();
    vi.advanceTimersByTime(2000);
    FakeSocket.last().send({ type: 'ha_status', status: 'connected' });
    const before = FakeSocket.made.length;
    FakeSocket.last().drop();
    vi.advanceTimersByTime(1000);
    expect(FakeSocket.made).toHaveLength(before + 1);
  });
});
