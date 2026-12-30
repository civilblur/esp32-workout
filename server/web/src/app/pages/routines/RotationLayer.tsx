/** EDIT ROTATION: the order's routines, moved, removed and added; SAVE ROTATION writes it at once. */
import { useState } from 'react';

import { SbBox, SbButton, SbField, SbIconButton, SbLayer, SbSelect, SbText } from '../../../ds';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError } from '../../../model/replica';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { useLeaveGuard } from '../../useLeaveGuard';
import { isOfflineError, useSaveWhenBack } from '../../useSaveWhenBack';
import { rotationWrites } from './routineDraft';

const words = copy.routines;

export function RotationLayer({ onClose }: { onClose: () => void }) {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const visible = snapshot.routines.filter((routine) => !routine.hidden);
  // The rotation this order started from: its base number goes with the write, so a change elsewhere is `stale`.
  const [taken, setTaken] = useState(snapshot.rotation);
  const stored = taken?.routineIds ?? [];
  const [ids, setIds] = useState(stored);
  const [busy, setBusy] = useState(false);
  const [problem, setProblem] = useState<string | null>(null);
  // An unchanged order is not written: it would beat a change still on the device (W6).
  const unchanged = JSON.stringify(ids) === JSON.stringify(stored);
  // A changed order is not dropped without asking (W34).
  const { confirm, ask } = useLeaveGuard(!unchanged);

  const nameOf = (id: string) => visible.find((routine) => routine.id === id)?.name ?? '';
  // A hidden or unknown routine does not show, and keeps its place. One held twice has a row for each.
  const rows = ids.flatMap((id, index) =>
    visible.some((routine) => routine.id === id)
      ? [{ id, index, key: `${id}:${ids.slice(0, index).filter((each) => each === id).length}` }]
      : [],
  );
  const swap = (a: number, b: number) => setIds(ids.map((id, i) => (i === a ? ids[b]! : i === b ? ids[a]! : id)));
  const save = () => {
    if (busy || unchanged) return;
    setBusy(true);
    setProblem(null);
    replica.save(rotationWrites({ ...replica.snapshot(), rotation: taken }, ids)).then(onClose, (error: unknown) => {
      setBusy(false);
      const stale = error instanceof StaleError;
      // On top of the newer record now: the next SAVE replaces it.
      if (stale) setTaken(replica.snapshot().rotation);
      setProblem(stale ? copy.stale : isOfflineError(error) ? copy.saveOffline : copy.saveFailed);
    });
  };
  // Not saved for want of the server: saved once it answers again (F08).
  useSaveWhenBack(problem === copy.saveOffline, save);

  return (
    <>
      <SbLayer
        open
        title={words.editRotation}
        onClose={() => ask(onClose)}
        footer={
          <SbButton variant="primary" label={words.rotationSave} disabled={unchanged} loading={busy} onClick={save} />
        }
      >
        {problem && <Warning>{problem}</Warning>}
        <SbBox as="ul" direction="column" gap="2xs">
          {rows.map((row, i) => (
            <SbBox as="li" key={row.key} direction="row" gap="2xs" align="center">
              <SbText variant="title" truncate className="min-w-0 grow">
                {nameOf(row.id)}
              </SbText>
              <SbIconButton
                icon="up"
                label={words.moveUpLabel(nameOf(row.id))}
                aria-disabled={i === 0}
                onClick={() => swap(row.index, rows[i - 1]!.index)}
              />
              <SbIconButton
                icon="down"
                label={words.moveDownLabel(nameOf(row.id))}
                aria-disabled={i === rows.length - 1}
                onClick={() => swap(row.index, rows[i + 1]!.index)}
              />
              <SbIconButton
                icon="close"
                tone="description"
                label={words.removeLabel(nameOf(row.id))}
                onClick={() => setIds(ids.filter((_, at) => at !== row.index))}
              />
            </SbBox>
          ))}
        </SbBox>
        <SbField label={words.addToRotation}>
          <SbSelect
            value=""
            options={[
              { value: '', label: words.pickRoutine },
              ...visible.filter((r) => !ids.includes(r.id)).map((r) => ({ value: r.id, label: r.name })),
            ]}
            onValueChange={(id) => setIds([...ids, id])}
          />
        </SbField>
      </SbLayer>
      {confirm}
    </>
  );
}
