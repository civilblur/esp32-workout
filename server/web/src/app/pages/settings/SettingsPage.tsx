/**
 * The settings (`WebSettings.dc.html`, without Home Assistant and the trigger buttons). Training and the rest alarm are
 * one record, so they share the page's SAVE.
 */
import { useState } from 'react';

import { SbBox, SbButton, SbPage } from '../../../ds';
import { settingsWrite, type TrainingSettings } from '../../../model/records';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError } from '../../../model/replica';
import { copy } from '../../copy';
import { hrefOf } from '../../router';
import { Warning } from '../../ServerBanner';
import { useLeaveGuard } from '../../useLeaveGuard';
import { headsUpMax, TrainingSection } from './TrainingSection';

const words = copy.settings;

const FIELDS = ['weeklyTarget', 'remindAfterDays', 'headsUpDays', 'restAlarm'] as const;

/** What is typed, and the record it was typed over. */
interface Edit {
  base: TrainingSettings;
  draft: TrainingSettings;
}

interface Held {
  /** While the draft differs from its base. */
  edit: Edit | null;
  problem: 'stale' | 'saveFailed' | null;
  busy: boolean;
}

const untouched: Held = { edit: null, problem: null, busy: false };

const changed = ({ base, draft }: Edit) => FIELDS.some((field) => draft[field] !== base[field]);
const unsaved = (edit: Edit) => (changed(edit) ? edit : null);

/** The draft on top of what is stored now (W8): a typed field stays, the others and the unknown keys follow. */
function rebase({ base, draft }: Edit, stored: TrainingSettings): Edit | null {
  const pick = <K extends (typeof FIELDS)[number]>(field: K): TrainingSettings[K] =>
    draft[field] === base[field] ? stored[field] : draft[field];
  const remindAfterDays = pick('remindAfterDays');
  const next: TrainingSettings = {
    ...stored,
    weeklyTarget: pick('weeklyTarget'),
    remindAfterDays,
    headsUpDays: pick('headsUpDays'),
    restAlarm: pick('restAlarm'),
  };
  if (next.headsUpDays !== stored.headsUpDays) {
    next.headsUpDays = Math.min(next.headsUpDays, headsUpMax(remindAfterDays));
  }
  return unsaved({ base: stored, draft: next });
}

export function SettingsPage() {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const [held, setHeld] = useState(untouched);
  const draft = held.edit?.draft ?? snapshot.settings;
  const dirty = held.edit !== null;
  const { confirm: leaveConfirm } = useLeaveGuard(dirty);

  const change = (next: TrainingSettings) =>
    setHeld((h) => ({ ...h, edit: unsaved({ base: h.edit?.base ?? snapshot.settings, draft: next }) }));

  const save = () => {
    if (held.busy || !held.edit) return;
    const sent = held.edit.draft;
    setHeld((h) => ({ ...h, busy: true, problem: null }));
    replica.save([settingsWrite(sent)]).then(
      // What was typed while the answer was out is still unsaved.
      () =>
        setHeld((h) => {
          const newer = h.edit && h.edit.draft !== sent ? { base: sent, draft: h.edit.draft } : null;
          return { ...untouched, edit: newer && rebase(newer, replica.snapshot().settings) };
        }),
      (error: unknown) => {
        const stale = error instanceof StaleError;
        setHeld((h) => ({
          busy: false,
          edit: stale && h.edit ? rebase(h.edit, replica.snapshot().settings) : h.edit,
          problem: stale ? 'stale' : 'saveFailed',
        }));
      },
    );
  };

  return (
    <SbPage
      title={words.title}
      back={{ label: copy.nav.more, href: hrefOf({ name: 'more' }) }}
      titlePlacement="bar"
      status={dirty ? copy.unsaved : undefined}
      actions={<SbButton label={copy.save} variant="primary" disabled={!dirty} loading={held.busy} onClick={save} />}
    >
      <SbBox direction="column" gap="lg">
        {held.problem && <Warning>{held.problem === 'stale' ? copy.stale : words.saveFailed}</Warning>}
        <SbBox direction="row" gap="lg" align="start" wrap>
          <TrainingSection draft={draft} onChange={change} className="min-w-0 grow-[999] basis-[32rem]" />
        </SbBox>
      </SbBox>
      {leaveConfirm}
    </SbPage>
  );
}
