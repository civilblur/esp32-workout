/** EDIT ROTATION: the order's routines, moved, removed and added; SAVE ROTATION writes it at once. */
import { useState } from 'react';

import { SbBox, SbButton, SbField, SbIconButton, SbLayer, SbText } from '../../../ds';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError } from '../../../model/replica';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { rotationWrites } from './routineDraft';

const words = copy.routines;

export function RotationLayer({ onClose }: { onClose: () => void }) {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const visible = snapshot.routines.filter((routine) => !routine.hidden);
  const [ids, setIds] = useState(() =>
    (snapshot.rotation?.routineIds ?? []).filter((id) => visible.some((routine) => routine.id === id)),
  );
  const [busy, setBusy] = useState(false);
  const [problem, setProblem] = useState<string | null>(null);

  const nameOf = (id: string) => visible.find((routine) => routine.id === id)?.name ?? '';
  const move = (from: number, to: number) => {
    const next = [...ids];
    next.splice(to, 0, ...next.splice(from, 1));
    setIds(next);
  };
  const save = () => {
    if (busy) return;
    setBusy(true);
    setProblem(null);
    replica.save(rotationWrites(replica.snapshot(), ids)).then(onClose, (error: unknown) => {
      setBusy(false);
      // The replica holds the newer record now: the next SAVE replaces it.
      setProblem(error instanceof StaleError ? copy.stale : words.saveFailed);
    });
  };

  return (
    <SbLayer
      open
      title={words.editRotation}
      onClose={onClose}
      footer={<SbButton variant="primary" label={words.rotationSave} loading={busy} onClick={save} />}
    >
      {problem && <Warning>{problem}</Warning>}
      <SbBox as="ul" direction="column" gap="2xs">
        {ids.map((id, i) => (
          <SbBox as="li" key={id} direction="row" gap="2xs" align="center">
            <SbText variant="title" truncate className="min-w-0 grow">
              {nameOf(id)}
            </SbText>
            <SbIconButton
              icon="up"
              label={words.moveUpLabel(nameOf(id))}
              aria-disabled={i === 0}
              onClick={() => move(i, i - 1)}
            />
            <SbIconButton
              icon="down"
              label={words.moveDownLabel(nameOf(id))}
              aria-disabled={i === ids.length - 1}
              onClick={() => move(i, i + 1)}
            />
            <SbIconButton
              icon="close"
              tone="description"
              label={words.removeLabel(nameOf(id))}
              onClick={() => setIds(ids.filter((each) => each !== id))}
            />
          </SbBox>
        ))}
      </SbBox>
      <SbField label={words.addToRotation}>
        <SbField.Select
          value=""
          options={[
            { value: '', label: words.addToRotation },
            ...visible.filter((r) => !ids.includes(r.id)).map((r) => ({ value: r.id, label: r.name })),
          ]}
          onValueChange={(id) => setIds([...ids, id])}
        />
      </SbField>
    </SbLayer>
  );
}
