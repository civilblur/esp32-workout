/**
 * Settings → HOME ASSISTANT (`WebSettings.dc.html`, spec 6e): the server's own login to Home Assistant (for the web
 * app only; the device keeps its own), then the choices: the `ha_settings` record and the trigger buttons, edited
 * under the page's SAVE like TRAINING (one save point per page). The lists come through the server's login.
 */
import { useEffect } from 'react';

import { SbBox, SbButton, SbCard, SbSegmented, SbStepper, SbText } from '../../../ds';
import type { HaOption } from '../../../api/types';
import {
  applyHaChange,
  notifyName,
  readHaSettings,
  type HaSettingsChange,
  type TriggerEdit,
} from '../../../model/haSettings';
import { HA_REST_ALARMS, type HaRestAlarm, type HaSettings } from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { formatTime } from '../../dates';
import { Warning } from '../../ServerBanner';
import { HaLogin } from './HaLogin';
import { HaPicker } from './HaPicker';
import { TriggerButtonsEditor } from './TriggerButtonsEditor';
import { useHaLists, type HaLists } from './useHaLists';
import { useHaStatus } from '../../haStatus';
import { hrefOf, useHash } from '../../router';

const words = copy.homeAssistant;

/** The section's id: the media bar's off notices lead here (`HA_SECTION_HREF`). */
export const HA_SECTION_ID = 'home-assistant';
export const HA_SECTION_HREF = `${hrefOf({ name: 'settings' })}#${HA_SECTION_ID}`;

/** Arriving with the section's `#`: it is scrolled to, once the page has been put at its top. */
function useScrolledToOnArrival() {
  const hash = useHash();
  useEffect(() => {
    if (hash === `#${HA_SECTION_ID}`) document.getElementById(HA_SECTION_ID)?.scrollIntoView?.({ block: 'start' });
  }, [hash]);
}

const notifyLabel = (id: string) => notifyName(id, words.notifyDefault);
const notifyOptionName = (option: HaOption) => notifyLabel(option.entity_id);

/** REFERENCE MAX steps to the next 5 %, within 1–100 (the device's slider). */
const stepMax = (value: number, direction: -1 | 1) =>
  direction > 0 ? Math.min(100, Math.floor(value / 5) * 5 + 5) : Math.max(1, Math.ceil(value / 5) * 5 - 5);

export interface HomeAssistantSectionProps {
  change: HaSettingsChange;
  onChange: (change: HaSettingsChange) => void;
  triggers: TriggerEdit;
  onTriggersChange: (edit: TriggerEdit) => void;
  className?: string;
}

export function HomeAssistantSection({ change, onChange, triggers, onTriggersChange, className }: HomeAssistantSectionProps) {
  const snapshot = useSnapshot();
  const status = useHaStatus();
  useScrolledToOnArrival();
  const reply = status.reply;
  const connected = reply?.status === 'connected';
  const lists = useHaLists(connected);
  const draft = applyHaChange(readHaSettings(snapshot), change);
  const set = (next: HaSettingsChange) => onChange({ ...change, ...next });
  // Only a form here can log in: elsewhere STATUS or the env login's reason says why the lists are off.
  const showsForm = reply !== null && reply.status === 'logged_out' && !reply.from_env;

  const updated = lists.fetchedAtMs === null ? null : formatTime(lists.fetchedAtMs);
  const action =
    connected && updated !== null ? (
      <SbBox direction="row" wrap align="center" gap="sm" className="gap-x-sb-md">
        <SbText variant="body" tone="description" className="tabular-nums">
          {words.updated(updated)}
        </SbText>
        <SbButton
          label={words.updateLists}
          ariaLabel={words.updateListsLabel(updated)}
          loading={lists.updating}
          onClick={lists.updateAll}
        />
      </SbBox>
    ) : undefined;

  const picker = (label: string, kind: 'media_player' | 'light' | 'presence', field: 'mediaPlayer' | 'referenceLight' | 'presenceSensor') => (
    <HaPicker
      label={label}
      kind={kind}
      value={draft[field]}
      onChange={(value) => set({ [field]: value })}
      list={lists.lists[kind]}
      on={connected}
      onRetry={() => lists.reload(kind)}
    />
  );

  return (
    <SbCard id={HA_SECTION_ID} title={words.title} action={action} className={className}>
      <SbBox direction="column" gap="lg">
        <HaLogin state={status} />
        <SbBox direction="column" gap="md" className="border-t border-sb-outline pt-sb-sm">
          {showsForm && (
            <SbText variant="body" tone="description" aria-live="polite">
              {words.logInFirst}
            </SbText>
          )}
          <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(15rem,1fr))] gap-sb-lg">
            <HaPicker
              label={words.notifyAction}
              kind="notify"
              value={draft.notifyAction ? { entityId: draft.notifyAction, name: notifyLabel(draft.notifyAction) } : null}
              onChange={(value) => set({ notifyAction: value?.entityId ?? null })}
              list={lists.lists.notify}
              on={connected}
              onRetry={() => lists.reload('notify')}
              nameOf={notifyOptionName}
            />
            {picker(words.mediaPlayer, 'media_player', 'mediaPlayer')}
            {picker(words.referenceLight, 'light', 'referenceLight')}
            <SbBox direction="column" gap="2xs">
              <SbText variant="label" tone="description" aria-hidden>
                {words.referenceMaxCaption}
              </SbText>
              <SbStepper
                label={words.referenceMax}
                value={draft.referenceMaxPct}
                min={1}
                max={100}
                stepTo={stepMax}
                unit={words.percent}
                lessLabel={words.lowerMax}
                moreLabel={words.raiseMax}
                onValueChange={(referenceMaxPct) => set({ referenceMaxPct })}
              />
            </SbBox>
            {picker(words.presenceSensor, 'presence', 'presenceSensor')}
          </SbBox>
          <RestAlarm draft={draft} set={set} lists={lists} on={connected} />
        </SbBox>
        <TriggerButtonsEditor
          edit={triggers}
          onEditChange={onTriggersChange}
          list={lists.lists.action}
          on={connected}
          onRetry={() => lists.reload('action')}
          autoWorkoutMusic={draft.autoWorkoutMusic}
          onAutoWorkoutMusicChange={(autoWorkoutMusic) => set({ autoWorkoutMusic })}
        />
      </SbBox>
    </SbCard>
  );
}

const alarmOptions = HA_REST_ALARMS.map((value) => ({ value, label: words.restAlarms[value] }));

/**
 * What the line under REST ALARM ON HOME ASSISTANT says, and whether it is what is missing (warn). Not connected,
 * NOTIFY and SPEAKER send nothing, and their pickers are off: it says that instead.
 */
function alarmLine(draft: HaSettings, connected: boolean): { text: string; warn: boolean } {
  if (draft.haRestAlarm !== 'off' && !connected) return { text: words.restAlarmNotConnected, warn: false };
  if (draft.haRestAlarm === 'notify') {
    return draft.notifyAction
      ? { text: words.restAlarmNotify(notifyLabel(draft.notifyAction)), warn: false }
      : { text: words.pickNotify, warn: true };
  }
  if (draft.haRestAlarm === 'speaker') {
    if (!draft.mediaPlayer) return { text: words.pickPlayer, warn: true };
    if (!draft.haRestAlarmVoice) return { text: words.pickVoice, warn: true };
    return { text: words.restAlarmSpeaker(draft.mediaPlayer.name), warn: false };
  }
  return { text: words.restAlarmOff, warn: false };
}

/**
 * REST ALARM ON HOME ASSISTANT (plan 6c's `ha_rest_alarm`, GLOSSARY "Rest alarm on Home Assistant"): what Home
 * Assistant does when a rest on the device runs out; VOICE only with SPEAKER. Not TRAINING's REST ALARM.
 */
function RestAlarm({
  draft,
  set,
  lists,
  on,
}: {
  draft: HaSettings;
  set: (change: HaSettingsChange) => void;
  lists: HaLists;
  on: boolean;
}) {
  const line = alarmLine(draft, on);
  // GLOSSARY "Voice": choosing Speaker with none picks the first by name (when the list can be read).
  const firstVoice = (alarm: HaRestAlarm): HaSettingsChange => {
    const voices = lists.lists.tts;
    if (alarm !== 'speaker' || draft.haRestAlarmVoice || !on || voices.phase !== 'loaded') return {};
    const first = [...voices.options].sort((a, b) => a.name.localeCompare(b.name, 'en', { sensitivity: 'base' }))[0];
    return first ? { haRestAlarmVoice: { entityId: first.entity_id, name: first.name } } : {};
  };
  return (
    <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(15rem,1fr))] items-start gap-sb-lg">
      <SbBox direction="column" gap="2xs">
        <SbText variant="label" tone="description" aria-hidden>
          {words.restAlarm}
        </SbText>
        <SbSegmented<HaRestAlarm>
          label={words.restAlarm}
          width="full"
          value={draft.haRestAlarm}
          options={alarmOptions}
          onValueChange={(haRestAlarm) => set({ haRestAlarm, ...firstVoice(haRestAlarm) })}
        />
        {line.warn ? (
          <Warning>{line.text}</Warning>
        ) : (
          <SbText variant="body" tone="description">
            {line.text}
          </SbText>
        )}
      </SbBox>
      {draft.haRestAlarm === 'speaker' && (
        <HaPicker
          label={words.voice}
          kind="tts"
          value={draft.haRestAlarmVoice}
          onChange={(haRestAlarmVoice) => set({ haRestAlarmVoice })}
          list={lists.lists.tts}
          on={on}
          onRetry={() => lists.reload('tts')}
        />
      )}
    </SbBox>
  );
}
