/**
 * The weight plates and handles (`WebEquipment.dc.html`), with the load of one dumbbell drawn from what is typed.
 * SAVE writes the changed rows in one batch.
 */
import { useState } from 'react';

import { SbBox, SbButton, SbPage } from '../../../ds';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError } from '../../../model/replica';
import { copy } from '../../copy';
import { hrefOf } from '../../router';
import { Warning } from '../../ServerBanner';
import { useLeaveGuard } from '../../useLeaveGuard';
import { isOfflineError, useSaveWhenBack } from '../../useSaveWhenBack';
import { PlatesCard } from './PlatesCard';
import {
  equipmentErrors,
  equipmentWrites,
  isEquipmentDirty,
  rebaseEquipment,
  startEquipmentDraft,
  type EquipmentDraft,
} from './equipmentDraft';
import { HandlesCard } from './HandlesCard';
import { LoadCard } from './LoadCard';

const words = copy.equipment;

interface Held {
  /** The draft while it differs from the records. */
  edit: EquipmentDraft | null;
  /** SAVE was pressed on a draft that cannot be saved: its errors show. */
  tried: boolean;
  problem: 'stale' | 'saveFailed' | 'offline' | null;
  busy: boolean;
}

const untouched: Held = { edit: null, tried: false, problem: null, busy: false };
const problems = { stale: copy.stale, saveFailed: copy.saveFailed, offline: copy.saveOffline };

export function EquipmentPage() {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const [held, setHeld] = useState(untouched);
  const draft = held.edit ?? startEquipmentDraft(snapshot);
  const dirty = held.edit !== null && isEquipmentDirty(held.edit);
  const { confirm: leaveConfirm } = useLeaveGuard(dirty);
  const errors = held.tried ? equipmentErrors(draft) : {};

  // While a SAVE is out the records are about to change: a value put back to the old one stays typed.
  const change = (next: EquipmentDraft) =>
    setHeld((h) => ({ ...h, edit: h.busy || isEquipmentDirty(next) ? next : null }));

  const save = () => {
    if (held.busy || !held.edit) return;
    const sent = held.edit;
    if (Object.keys(equipmentErrors(sent)).length > 0) return setHeld((h) => ({ ...h, tried: true }));
    const writes = equipmentWrites(sent, replica.snapshot());
    if (writes.length === 0) return setHeld(untouched);
    setHeld((h) => ({ ...h, busy: true, problem: null }));
    replica.save(writes).then(
      () =>
        setHeld((h) => {
          // What was typed while the answer was out is still unsaved.
          const newer = h.edit && h.edit !== sent ? rebaseEquipment(h.edit, replica.snapshot(), sent) : null;
          return { ...untouched, edit: newer && isEquipmentDirty(newer) ? newer : null };
        }),
      (error: unknown) => {
        const stale = error instanceof StaleError;
        setHeld((h) => {
          const edit = stale && h.edit ? rebaseEquipment(h.edit, replica.snapshot()) : h.edit;
          // The other writer may have made the very same change, or the value was put back while the answer was out:
          // then there is nothing to say or save (offline either: nothing waits for the server).
          const failed = isOfflineError(error) ? 'offline' : 'saveFailed';
          if (!edit || !isEquipmentDirty(edit)) {
            return { ...untouched, problem: stale || failed === 'offline' ? null : failed };
          }
          return { ...h, busy: false, edit, problem: stale ? 'stale' : failed };
        });
      },
    );
  };

  // Not saved for want of the server: saved once it answers again (F08).
  useSaveWhenBack(held.problem === 'offline', save);

  return (
    <SbPage
      title={words.title}
      back={{ label: copy.nav.more, href: hrefOf({ name: 'more' }) }}
      titlePlacement="bar"
      status={dirty ? copy.unsaved : undefined}
      actions={
        <SbButton
          label={copy.save}
          ariaLabel={words.saveLabel}
          variant="primary"
          disabled={!dirty}
          loading={held.busy}
          onClick={save}
        />
      }
    >
      <SbBox direction="column" gap="lg">
        {held.problem && <Warning>{problems[held.problem]}</Warning>}
        <SbBox direction="row" gap="lg" align="stretch" wrap>
          <PlatesCard draft={draft} errors={errors} onChange={change} />
          <HandlesCard draft={draft} errors={errors} onChange={change} />
        </SbBox>
        <LoadCard draft={draft} />
      </SbBox>
      {leaveConfirm}
    </SbPage>
  );
}
