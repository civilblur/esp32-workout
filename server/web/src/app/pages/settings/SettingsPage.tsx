/**
 * The settings (`WebSettings.dc.html`). TRAINING and REST ALARM (the `settings` record, and the rest alarm's
 * `ha_settings` choices) and HOME ASSISTANT's choices (the `ha_settings` and `trigger` records) share the page's SAVE,
 * one batch; devices, MCP tokens, accounts and the Home Assistant login act at once.
 */
import { useState } from 'react';

import { SbBox, SbButton, SbPage } from '../../../ds';
import type { WebWrite } from '../../../api/types';
import {
  emptyTriggerEdit,
  haChanged,
  hasWaitingTriggers,
  pruneHaChange,
  pruneTriggerEdit,
  readHaSettings,
  triggerWrites,
  writeHaSettings,
  type HaSettingsChange,
  type TriggerEdit,
} from '../../../model/haSettings';
import { settingsWrite, type TrainingSettings } from '../../../model/records';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError } from '../../../model/replica';
import { copy } from '../../copy';
import { hrefOf } from '../../router';
import { Warning } from '../../ServerBanner';
import { useLeaveGuard } from '../../useLeaveGuard';
import { isOfflineError, useSaveWhenBack } from '../../useSaveWhenBack';
import { AccountsSection } from './AccountsSection';
import { DevicesSection } from './DevicesSection';
import { HomeAssistantSection } from './HomeAssistantSection';
import { McpTokensSection } from './McpTokensSection';
import { RestAlarmSection } from './RestAlarmSection';
import { headsUpMax, TrainingSection } from './TrainingSection';
import { useHaLists } from './useHaLists';
import { useHaStatus } from '../../haStatus';

const words = copy.settings;

const FIELDS = ['weeklyTarget', 'remindAfterDays', 'headsUpDays', 'restAlarm', 'restAlarmStopS'] as const;

/** What is typed, and the record it was typed over. */
interface Edit {
  base: TrainingSettings;
  draft: TrainingSettings;
}

interface Held {
  /** While the draft differs from its base. */
  edit: Edit | null;
  problem: 'stale' | 'saveFailed' | 'offline' | null;
  /** With `stale`: what the other side set in the fields typed here (F17). */
  theirs: string[];
  busy: boolean;
}

const untouched: Held = { edit: null, problem: null, theirs: [], busy: false };

/** A field's label and its value as the page shows it. */
function shown(field: (typeof FIELDS)[number], s: TrainingSettings): [string, string] {
  switch (field) {
    case 'weeklyTarget':
      return [words.weeklyTarget, String(s.weeklyTarget)];
    case 'remindAfterDays':
      return [words.reminderAfter, String(s.remindAfterDays)];
    case 'headsUpDays':
      return [words.headsUp, s.headsUpDays === 0 ? words.off : String(s.headsUpDays)];
    case 'restAlarm':
      return [words.sound, words.alarms[s.restAlarm]];
    case 'restAlarmStopS':
      return [words.alarmStopsAfter, words.alarmStops[s.restAlarmStopS]];
  }
}

/** The fields typed here that the other side changed too, with the value it set (F17). */
function theirChanges({ base, draft }: Edit, stored: TrainingSettings): string[] {
  return FIELDS.filter((f) => draft[f] !== base[f] && stored[f] !== base[f] && stored[f] !== draft[f]).map((f) =>
    copy.isNow(...shown(f, stored)),
  );
}

const changed = ({ base, draft }: Edit) => FIELDS.some((field) => draft[field] !== base[field]);
const unsaved = (edit: Edit) => (changed(edit) ? edit : null);

/** The device's range for the one field bounded by another: nothing outside it is shown as typed or written. */
const inRange = (s: TrainingSettings): TrainingSettings => ({
  ...s,
  headsUpDays: Math.min(Math.max(s.headsUpDays, 0), headsUpMax(s.remindAfterDays)),
});

/** The draft on top of what is stored now (W8): a typed field stays, the others and the unknown keys follow. */
function rebase({ base, draft }: Edit, stored: TrainingSettings): Edit | null {
  const pick = <K extends (typeof FIELDS)[number]>(field: K): TrainingSettings[K] =>
    draft[field] === base[field] ? stored[field] : draft[field];
  const next = inRange({
    ...stored,
    weeklyTarget: pick('weeklyTarget'),
    remindAfterDays: pick('remindAfterDays'),
    headsUpDays: pick('headsUpDays'),
    restAlarm: pick('restAlarm'),
    restAlarmStopS: pick('restAlarmStopS'),
  });
  return unsaved({ base: stored, draft: next });
}

export function SettingsPage({ username }: { username: string }) {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const [held, setHeld] = useState(untouched);
  // HOME ASSISTANT's choices: what was changed, laid over what is stored now (`haSettings.ts`).
  const [haChange, setHaChange] = useState<HaSettingsChange>({});
  const [triggers, setTriggers] = useState<TriggerEdit>(emptyTriggerEdit);
  // Home Assistant's status and lists, read once for REST ALARM's and HOME ASSISTANT's pickers.
  const haStatus = useHaStatus();
  const lists = useHaLists(haStatus.reply?.status === 'connected');
  // Bumped when ACCOUNTS removed MCP tokens on the server: MCP TOKENS reads its list again.
  const [tokensRead, setTokensRead] = useState(0);
  const draft = held.edit?.draft ?? snapshot.settings;
  const haWrites = (s = snapshot): WebWrite[] => [
    ...(haChanged(readHaSettings(s), haChange) ? [writeHaSettings(s, haChange)] : []),
    ...triggerWrites(s, triggers),
  ];
  const canSave = held.edit !== null || haWrites().length > 0;
  // A new trigger row with a label but nothing to run can't be written yet, but leaving would lose it.
  const dirty = canSave || hasWaitingTriggers(snapshot, triggers);
  const { confirm: leaveConfirm } = useLeaveGuard(dirty);

  const change = (next: TrainingSettings) =>
    setHeld((h) => {
      const edit = { base: h.edit?.base ?? snapshot.settings, draft: inRange(next) };
      // While SAVE is out the base is about to move: a value taken back to it is still a change.
      return { ...h, edit: h.busy ? edit : unsaved(edit) };
    });

  const save = () => {
    const ha = haWrites();
    if (held.busy || (!held.edit && ha.length === 0)) return;
    const sent = held.edit?.draft ?? null;
    setHeld((h) => ({ ...h, busy: true, problem: null }));
    replica.save([...(sent ? [settingsWrite(sent)] : []), ...ha]).then(
      // What was typed while the answer was out is still unsaved.
      () => {
        const stored = replica.snapshot();
        setHaChange((c) => pruneHaChange(readHaSettings(stored), c));
        setTriggers((t) => pruneTriggerEdit(stored, t));
        setHeld((h) => {
          if (!sent) return { ...untouched, edit: h.edit && rebase(h.edit, stored.settings) };
          const newer = h.edit && h.edit.draft !== sent ? { base: sent, draft: h.edit.draft } : null;
          return { ...untouched, edit: newer && rebase(newer, stored.settings) };
        });
      },
      (error: unknown) => {
        const stale = error instanceof StaleError;
        const stored = replica.snapshot().settings;
        setHeld((h) => {
          const edit = h.edit && (stale ? rebase(h.edit, stored) : unsaved(h.edit));
          // With nothing left to replace there is nothing to say (HOME ASSISTANT's changes lie over the stored records).
          const left = edit !== null || haWrites(replica.snapshot()).length > 0;
          const problem = stale ? 'stale' : isOfflineError(error) ? 'offline' : 'saveFailed';
          const theirs = stale && h.edit ? theirChanges(h.edit, stored) : [];
          return { busy: false, edit, problem: left ? problem : null, theirs };
        });
      },
    );
  };
  // Not saved for want of the server: saved once it answers again (F08).
  useSaveWhenBack(held.problem === 'offline', save);
  const problemText = {
    stale: held.theirs.length > 0 ? copy.staleNow(...held.theirs) : copy.stale,
    offline: copy.saveOffline,
    saveFailed: copy.saveFailed,
  };

  return (
    <SbPage
      title={words.title}
      back={{ label: copy.nav.more, href: hrefOf({ name: 'more' }) }}
      titlePlacement="bar"
      status={dirty ? copy.unsaved : undefined}
      actions={<SbButton label={copy.save} variant="primary" disabled={!canSave} loading={held.busy} onClick={save} />}
    >
      <SbBox direction="column" gap="lg">
        {held.problem && <Warning>{problemText[held.problem]}</Warning>}
        <SbBox direction="row" gap="lg" align="start" wrap>
          <SbBox direction="column" gap="lg" className="min-w-0 grow-[999] basis-[32rem]">
            <TrainingSection draft={draft} onChange={change} />
            <RestAlarmSection
              training={draft}
              onTrainingChange={change}
              change={haChange}
              onChange={setHaChange}
              status={haStatus}
              lists={lists}
            />
            <HomeAssistantSection
              change={haChange}
              onChange={setHaChange}
              triggers={triggers}
              onTriggersChange={setTriggers}
              status={haStatus}
              lists={lists}
            />
          </SbBox>
          <SbBox direction="column" gap="lg" className="min-w-0 grow basis-[20rem]">
            <DevicesSection />
            <McpTokensSection key={tokensRead} username={username} />
            <AccountsSection username={username} onTokensRemoved={() => setTokensRead((n) => n + 1)} />
          </SbBox>
        </SbBox>
      </SbBox>
      {leaveConfirm}
    </SbPage>
  );
}
