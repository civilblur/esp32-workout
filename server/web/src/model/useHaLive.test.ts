import { act, renderHook } from '@testing-library/react';
import { createElement, type ReactNode } from 'react';

import { fakeApi } from '../../test/fakeApi';
import { FakeSocket } from '../../test/fakeSocket';
import { seedRecords } from '../../test/snapshot';
import type { PulledRecord } from '../api/types';
import { memoryStore } from './localStore';
import { SEED_HA_SETTINGS_ID } from './records';
import { Replica } from './replica';
import { ReplicaProvider } from './ReplicaProvider';
import { noteServerTime, resetServerClockForTest } from './serverClock';
import { useHaLiveLight, useHaLive, useHaLiveStatus } from './useHaLive';

const PLAYER = 'media_player.living_room';
const T = Date.UTC(2026, 11, 28, 10, 0);

const haSettings = (mediaPlayer: string | null, more: Record<string, unknown> = {}): PulledRecord => ({
  id: SEED_HA_SETTINGS_ID,
  kind: 'ha_settings',
  changed_at_ms: 5,
  approx: false,
  writer: 'w',
  hidden: false,
  data: {
    media_player: mediaPlayer && { entity_id: mediaPlayer, name: 'Living room speaker' },
    presence_sensor: null,
    reference_light: null,
    reference_max_pct: 70,
    notify_action: null,
    auto_workout_music: false,
    ...more,
  },
  change_no: 9000,
});

async function live(
  mediaPlayer: string | null = PLAYER,
  use: () => unknown = useHaLive,
  more: Record<string, unknown> = {},
) {
  const records = [...seedRecords.filter((r) => r.kind !== 'ha_settings'), haSettings(mediaPlayer, more)];
  const api = fakeApi({ changes: () => Promise.resolve({ records, next: 9999, more: false, db_id: 'd'.repeat(32) }) });
  const replica = new Replica(api, { store: memoryStore() });
  await replica.load();
  vi.useFakeTimers();
  vi.setSystemTime(T);
  const wrapper = ({ children }: { children: ReactNode }) => createElement(ReplicaProvider, { replica, children });
  let renders = 0;
  const hook = renderHook(
    () => {
      renders += 1;
      return use() as ReturnType<typeof useHaLive>;
    },
    { wrapper },
  );
  const socket = FakeSocket.last();
  act(() => socket.open());
  const send = (message: unknown) => act(() => socket.send(message));
  return { hook, send, renders: () => renders };
}

const playing = (over: Record<string, unknown> = {}, entityId = PLAYER, state = 'playing') => ({
  type: 'ha_state',
  entity_id: entityId,
  state,
  attributes: {
    media_title: 'Midnight City',
    media_artist: 'M83',
    media_duration: 243,
    media_position: 100,
    media_position_updated_at: new Date(T - 4000).toISOString(),
    volume_level: 0.45,
    ...over,
  },
});

afterEach(() => {
  vi.useRealTimers();
  resetServerClockForTest();
});

test('no status before the first ha_status, then the one the server says', async () => {
  const { hook, send } = await live();
  expect(hook.result.current).toEqual({ status: null, player: null });
  send({ type: 'ha_status', status: 'unreachable' });
  expect(hook.result.current.status).toBe('unreachable');
  send({ type: 'ha_status', status: 'connected' });
  expect(hook.result.current.status).toBe('connected');
});

test("the chosen media player's ha_state is the player", async () => {
  const { hook, send } = await live();
  send({ type: 'ha_status', status: 'connected' });
  send(playing());
  expect(hook.result.current.player).toEqual({
    entityId: PLAYER,
    state: 'playing',
    title: 'Midnight City',
    artist: 'M83',
    durationS: 243,
    positionS: 104,
    volumePct: 45,
  });
});

test("another entity's ha_state is not taken: a player no longer chosen is stale", async () => {
  const { hook, send } = await live();
  send(playing({}, 'media_player.kitchen'));
  expect(hook.result.current.player).toBeNull();
});

test("with a volume control: the player's song, the volume control's level", async () => {
  const AMP = 'media_player.amp';
  const { hook, send } = await live(PLAYER, useHaLive, { media_volume: { entity_id: AMP, name: 'Amp' } });
  send(playing());
  expect(hook.result.current.player).toMatchObject({ title: 'Midnight City', volumePct: null });  // the amp not heard
  send(playing({ volume_level: 0.2 }, AMP, 'on'));
  expect(hook.result.current.player).toMatchObject({ entityId: PLAYER, title: 'Midnight City', volumePct: 20 });
  send(playing({ volume_level: 0.9 }));  // the player's own level counts no more
  expect(hook.result.current.player?.volumePct).toBe(20);
});

test("with a volume level (owner 2026-12-30): the level's level shows, not the volume control's", async () => {
  const AMP = 'media_player.amp';
  const RECEIVER = 'media_player.receiver';
  const { hook, send } = await live(PLAYER, useHaLive, {
    media_volume: { entity_id: AMP, name: 'Amp' },
    media_volume_level: { entity_id: RECEIVER, name: 'Receiver' },
  });
  send(playing());
  send(playing({ volume_level: 0.5 }, AMP, 'on'));
  expect(hook.result.current.player?.volumePct).toBeNull(); // the receiver not heard: no guess from the amp
  send(playing({ volume_level: 0.3 }, RECEIVER, 'on'));
  expect(hook.result.current.player?.volumePct).toBe(30);
});

test("the relative brightness light's level, for the web's dimming", async () => {
  const { hook, send } = await live(PLAYER, useHaLiveLight, {
    reference_light: { entity_id: 'light.living_room', name: 'Living room' },
    reference_max_pct: 70,
  });
  expect(hook.result.current).toEqual({ pct: null, strongestPct: 70 });
  send({ type: 'ha_state', entity_id: 'light.living_room', state: 'on', attributes: { brightness: 89 } });
  expect((hook.result.current as unknown as ReturnType<typeof useHaLiveLight>).pct).toBe(35);
  send({ type: 'ha_state', entity_id: 'light.living_room', state: 'off', attributes: {} });
  expect((hook.result.current as unknown as ReturnType<typeof useHaLiveLight>).pct).toBe(0);
});

test('no media player chosen: no player, whatever comes', async () => {
  const { hook, send } = await live(null);
  send(playing());
  expect(hook.result.current.player).toBeNull();
});

test('the position counts once a second while playing, and stops at the duration', async () => {
  const { hook, send } = await live();
  send(playing({ media_position: 240 }));
  expect(hook.result.current.player?.positionS).toBe(243);
  send(playing());
  expect(hook.result.current.player?.positionS).toBe(104);
  act(() => vi.advanceTimersByTime(1000));
  expect(hook.result.current.player?.positionS).toBe(105);
  act(() => vi.advanceTimersByTime(2000));
  expect(hook.result.current.player?.positionS).toBe(107);
});

test('paused, the position stays where Home Assistant put it', async () => {
  const { hook, send } = await live();
  send(playing({}, PLAYER, 'paused'));
  expect(hook.result.current.player?.positionS).toBe(100);
  act(() => vi.advanceTimersByTime(3000));
  expect(hook.result.current.player?.positionS).toBe(100);
});

test("the position counts by the server's time, not this browser's clock", async () => {
  const { hook, send } = await live();
  // The server is 10 s ahead of this browser.
  noteServerTime(Date.now() + 10_000, Date.now(), Date.now());
  send(playing());
  expect(hook.result.current.player?.positionS).toBe(114);
});

test('what Home Assistant does not say is null', async () => {
  const { hook, send } = await live();
  send({ type: 'ha_state', entity_id: PLAYER, state: 'idle', attributes: {} });
  expect(hook.result.current.player).toEqual({
    entityId: PLAYER,
    state: 'idle',
    title: null,
    artist: null,
    durationS: null,
    positionS: null,
    volumePct: null,
  });
});

test('the status alone does not redraw with the position each second', async () => {
  const { hook, send, renders } = await live(PLAYER, useHaLiveStatus);
  send({ type: 'ha_status', status: 'connected' });
  expect(hook.result.current).toBe('connected');
  send(playing());
  const before = renders();
  act(() => vi.advanceTimersByTime(3000));
  expect(renders()).toBe(before);
});

test('the changes channel lost: no status, no player, and the position no longer counts', async () => {
  const { hook, send, renders } = await live();
  send({ type: 'ha_status', status: 'connected' });
  send(playing());
  expect(hook.result.current.status).toBe('connected');
  expect(hook.result.current.player?.positionS).toBe(104);
  act(() => FakeSocket.last().drop());
  // A second's grace, for a channel that opens again at once (a return to the tab).
  act(() => vi.advanceTimersByTime(999));
  expect(hook.result.current.status).toBe('connected');
  act(() => vi.advanceTimersByTime(1));
  expect(hook.result.current.status).toBeNull();
  expect(hook.result.current.player).toBeNull();
  const before = renders();
  act(() => vi.advanceTimersByTime(3000));
  expect(renders()).toBe(before);
});

test('a channel opened again within the grace keeps what was heard: no blink on a return to the tab', async () => {
  const { hook, send } = await live();
  send({ type: 'ha_status', status: 'connected' });
  send(playing());
  act(() => window.dispatchEvent(new Event('online')));
  expect(hook.result.current.status).toBe('connected');
  act(() => FakeSocket.last().open());
  act(() => vi.advanceTimersByTime(5000));
  expect(hook.result.current.status).toBe('connected');
  expect(hook.result.current.player?.title).toBe('Midnight City');
});
