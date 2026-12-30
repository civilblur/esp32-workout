/** The settings page over a fake server and a fake Home Assistant client, for HOME ASSISTANT's tests. */
import { act, render, screen } from '@testing-library/react';
import { useEffect } from 'react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../../test/fakeApi';
import { setTestWidth } from '../../../../test/setup';
import { seedRecords } from '../../../../test/snapshot';
import type { HaApi } from '../../../api/ha';
import type { HaOption, HaOptionKind, HaStatus, HaStatusReply, PulledRecord, WebWrite } from '../../../api/types';
import { SbProvider } from '../../../ds';
import { SEED_HA_SETTINGS_ID } from '../../../model/records';
import { Replica } from '../../../model/replica';
import { ReplicaProvider } from '../../../model/ReplicaProvider';
import { AppServicesProvider } from '../../context';
import { HaStatusProvider, useSharedHaStatus } from '../../haStatus';
import { copy } from '../../copy';
import { SettingsPage } from './SettingsPage';

export const words = copy.homeAssistant;
const DB = 'd'.repeat(32);
/** 07:30 in the tests' time zone (Europe/Stockholm). */
export const FETCHED_AT = Date.UTC(2026, 11, 28, 6, 30);

export const status = (over: Partial<HaStatusReply> = {}): HaStatusReply => ({
  status: 'connected',
  url: 'http://192.168.1.20:8123',
  username: 'anna',
  from_env: false,
  env_error: null,
  ...over,
  // The env login in use means one is set.
  env_login: over.env_login ?? over.from_env ?? false,
  env_username: over.env_username ?? null,
  env_login_blocked: over.env_login_blocked ?? false,
});

export const loggedOut = status({ status: 'logged_out', url: null, username: null });

const option = (entity_id: string, name: string, state: string | null = null): HaOption => ({ entity_id, name, state });

export const lists: Record<HaOptionKind, HaOption[]> = {
  media_player: [
    option('media_player.bedroom', 'Bedroom speaker', 'idle'),
    option('media_player.kitchen', 'Kitchen speaker', 'paused'),
    option('media_player.living_room', 'Living room speaker', 'playing'),
    option('media_player.office', 'Office speaker', 'unavailable'),
  ],
  light: [option('light.living_room', 'Living room lights', 'on')],
  presence: [option('binary_sensor.living_room', 'Living room presence', 'off')],
  notify: [option('notify.mobile_app_phone', 'mobile_app_phone'), option('notify.notify', 'notify')],
  action: [
    option('script.shuffle', 'Shuffle playlist', 'off'),
    option('script.workout', 'Workout playlist', 'off'),
    option('scene.lights_down', 'Lights down', 'unknown'),
  ],
};

export function fakeHa(over: Partial<HaApi> = {}): HaApi {
  return {
    status: vi.fn(() => Promise.resolve(status())),
    login: vi.fn(() => Promise.resolve({ result: 'logged_in' as const })),
    sendCode: vi.fn(() => Promise.resolve({ result: 'logged_in' as const })),
    logout: vi.fn(() => Promise.resolve()),
    retry: vi.fn(() => Promise.resolve({ result: 'tried' as const })),
    options: vi.fn((kind: HaOptionKind) => Promise.resolve({ options: lists[kind], fetched_at_ms: FETCHED_AT })),
    act: vi.fn(() => Promise.resolve()),
    restAlarmTest: vi.fn(() => Promise.resolve()),
    restAlarmTestStop: vi.fn(() => Promise.resolve()),
    ...over,
  };
}

export const haRecord = (data: Record<string, unknown>): Omit<PulledRecord, 'change_no'> => ({
  id: SEED_HA_SETTINGS_ID,
  kind: 'ha_settings',
  changed_at_ms: 5,
  approx: false,
  writer: 'w',
  hidden: false,
  data,
});

export const triggerRecord = (id: string, data: Record<string, unknown>): Omit<PulledRecord, 'change_no'> => ({
  id: id.repeat(32).slice(0, 32),
  kind: 'trigger',
  changed_at_ms: 5,
  approx: false,
  writer: 'w',
  hidden: false,
  data,
});

/** The fixture's choices: Living room speaker, Phone, Speaker; the voice of an older record, ignored and kept. */
export const chosen = {
  media_player: { entity_id: 'media_player.living_room', name: 'Living room speaker' },
  presence_sensor: { entity_id: 'binary_sensor.living_room', name: 'Living room presence' },
  reference_light: { entity_id: 'light.living_room', name: 'Living room lights' },
  reference_max_pct: 70,
  notify_action: 'notify.mobile_app_phone',
  auto_workout_music: false,
  ha_rest_alarm: 'speaker',
  ha_rest_alarm_voice: { entity_id: 'tts.piper', name: 'Piper' },
  board_only: 'kept',
};

interface Options {
  ha?: HaApi;
  records?: Omit<PulledRecord, 'change_no'>[];
  width?: number;
}

export async function openHa({ ha = fakeHa(), records = [haRecord(chosen)], width = 1280 }: Options = {}) {
  setTestWidth(width);
  const held = new Map(seedRecords.map((r) => [r.id, r]));
  let last = seedRecords.length;
  const put = (record: Omit<PulledRecord, 'change_no'>) => {
    const stored = { ...record, change_no: ++last };
    held.set(record.id, stored);
    return stored;
  };
  records.forEach(put);
  const api = fakeApi({
    changes: (since) =>
      Promise.resolve({
        records: [...held.values()].filter((r) => r.change_no > since).sort((a, b) => a.change_no - b.change_no),
        next: last,
        more: false,
        db_id: DB,
      }),
    writeRecords: (writes: WebWrite[]) =>
      Promise.resolve({
        db_id: DB,
        records: writes.map(({ id, kind, hidden, data }) =>
          put({ id, kind, hidden, data, changed_at_ms: 9, approx: false, writer: 'web' }),
        ),
      }),
  });
  const replica = new Replica(api);
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} ha={ha} now={() => FETCHED_AT}>
        <ReplicaProvider replica={replica}>
          <HaStatusProvider>
            <LiveStatus />
            <SettingsPage username="alex" />
          </HaStatusProvider>
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  const written = () => vi.mocked(api.writeRecords).mock.calls.map(([writes]) => writes);
  return { user: userEvent.setup(), api, ha, replica, written };
}

/** The shared status' `setStatus`, as the changes channel's `ha_status` reaches it (`liveStatus`). */
const live: { set?: (status: HaStatus) => void } = {};
function LiveStatus() {
  const set = useSharedHaStatus()?.setStatus;
  useEffect(() => {
    live.set = set;
  }, [set]);
  return null;
}

/** An `ha_status` from the changes channel. */
export async function liveStatus(status: HaStatus) {
  await act(async () => live.set?.(status));
}

export const section = () => screen.getByRole('region', { name: words.title });
export const alarmSection = () => screen.getByRole('region', { name: copy.settings.restAlarm });
export const picker = (name: string) => screen.getByRole('combobox', { name });
export const saveButton = () => screen.getByRole('button', { name: copy.save });
