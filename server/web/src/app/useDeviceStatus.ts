/** When the device last reached the server (ruling W33). */
import { useEffect, useState } from 'react';

import type { DeviceRow } from '../api/types';
import { localDay } from '../model/days';
import { formatDayMonth, formatTime } from './dates';
import { useReplica } from '../model/ReplicaProvider';
import { useApi, useNow } from './context';
import { copy } from './copy';

export interface DeviceStatus {
  name: string | null;
  text: string;
}

/** Of the newest device that is not revoked. */
export function deviceStatusText(devices: DeviceRow[], nowMs: number): DeviceStatus {
  const [newest] = devices
    .filter((device) => !device.revoked)
    .sort((a, b) => (b.last_seen_ms ?? 0) - (a.last_seen_ms ?? 0));
  if (!newest) return { name: null, text: copy.frame.noDevice };
  const seen = newest.last_seen_ms;
  if (seen === null) return { name: newest.name, text: copy.frame.neverSynced };
  const day = localDay(seen);
  const when = day === localDay(nowMs) ? formatTime(seen) : formatDayMonth(day);
  return { name: newest.name, text: copy.frame.synced(when) };
}

/** Read at the start and with each exchange of the replica (every 60 s). Empty until the first answer. */
export function useDeviceStatus(): DeviceStatus {
  const api = useApi();
  const now = useNow();
  const replica = useReplica();
  const [devices, setDevices] = useState<DeviceRow[] | null>(null);

  useEffect(() => {
    let live = true;
    // A failed read keeps what was shown; a lost session is the API client's to report.
    const read = () =>
      void api
        .devices()
        .then((rows) => {
          if (live) setDevices(rows);
        })
        .catch(() => {});
    read();
    const stop = replica.subscribeExchanges(read);
    return () => {
      live = false;
      stop();
    };
  }, [api, replica]);

  return devices === null ? { name: null, text: '' } : deviceStatusText(devices, now());
}
