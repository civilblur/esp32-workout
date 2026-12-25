/** DEVICES: the paired displays, removing one and pairing another (rulings W32, W33). */
import { useCallback, useEffect, useRef, useState } from 'react';

import { SbBox, SbButton, SbCard, SbConfirm, SbText } from '../../../ds';
import type { DeviceRow } from '../../../api/types';
import { useReplica } from '../../../model/ReplicaProvider';
import { useApi, useNow } from '../../context';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { deviceStatusText } from '../../useDeviceStatus';
import { codeOf, failureText } from './failureText';
import { PairingLayer } from './PairingLayer';
import { ListFailed, Row } from './parts';
import { useServerList } from './useServerList';

const words = copy.settings;

export function DevicesSection() {
  const api = useApi();
  const now = useNow();
  const replica = useReplica();
  const read = useCallback(() => api.devices(), [api]);
  const { items, failed, reload } = useServerList(read);
  const [pairing, setPairing] = useState(false);
  const [asked, setAsked] = useState<DeviceRow | null>(null);
  const [busy, setBusy] = useState(false);
  const [problem, setProblem] = useState<string | null>(null);
  const sending = useRef(false);

  // The sync times move with the replica's exchanges.
  useEffect(() => replica.subscribeExchanges(() => void reload()), [replica, reload]);

  // An exchange also reaches the side menu's device status, and this list.
  const changed = useCallback(() => {
    void reload();
    void replica.refresh().catch(() => {});
  }, [reload, replica]);

  const remove = async (device: DeviceRow) => {
    if (sending.current) return;
    sending.current = true;
    setBusy(true);
    setProblem(null);
    try {
      await api.revokeDevice(device.id);
      changed();
    } catch (error) {
      // Gone already: the new list says so.
      if (codeOf(error) === 'not_found') changed();
      else setProblem(failureText(codeOf(error)));
    }
    sending.current = false;
    setBusy(false);
    setAsked(null);
  };

  const devices = items?.filter((device) => !device.revoked);

  return (
    <SbCard title={words.devices}>
      {problem && <Warning>{problem}</Warning>}
      {!devices && failed && <ListFailed onRetry={() => void reload()} />}
      {devices?.length === 0 && (
        <SbText variant="body" tone="description">
          {copy.frame.noDevice}
        </SbText>
      )}
      {devices && devices.length > 0 && (
        <SbBox as="ul" aria-label={words.devices}>
          {devices.map((device) => (
            <Row
              key={device.id}
              action={
                <SbButton
                  variant="ghost"
                  label={words.remove}
                  ariaLabel={words.removeDevice(device.name)}
                  onClick={() => setAsked(device)}
                />
              }
            >
              <SbText variant="title">{device.name}</SbText>
              <SbText variant="body" tone="description" className="tabular-nums">
                {deviceStatusText([device], now()).text}
              </SbText>
            </Row>
          ))}
        </SbBox>
      )}
      <SbBox>
        <SbButton label={words.pair} iconStart="plus" onClick={() => setPairing(true)} />
      </SbBox>
      {pairing && <PairingLayer onClose={() => setPairing(false)} onPaired={changed} />}
      <SbConfirm
        open={asked !== null}
        title={words.removeDeviceTitle(asked?.name ?? '')}
        description={words.removeDeviceBody}
        confirmLabel={words.remove}
        busy={busy}
        onConfirm={() => asked && void remove(asked)}
        onCancel={() => setAsked(null)}
      />
    </SbCard>
  );
}
