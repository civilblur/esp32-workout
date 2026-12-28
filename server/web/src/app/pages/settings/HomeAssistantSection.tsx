/**
 * Settings → HOME ASSISTANT (`WebSettings.dc.html`, spec 6e): the server's own login to Home Assistant (for the web
 * app only; the device keeps its own), then the choices: the `ha_settings` record and the trigger buttons, edited
 * under the page's SAVE like TRAINING (one save point per page). The lists come through the server's login.
 */
import { useEffect, useState } from 'react';

import { SbBox, SbButton, SbCard, SbSegmented, SbStepper, SbText } from '../../../ds';
import { ApiError } from '../../../api/client';
import type { HaOption } from '../../../api/types';
import {
  applyHaChange,
  notifyName,
  readHaSettings,
  type HaSettingsChange,
  type TriggerEdit,
} from '../../../model/haSettings';
import {
  HA_REST_ALARMS,
  type HaRestAlarm,
  type HaSettings,
  type RestAlarm as RestAlarmSound,
  type TrainingSettings,
} from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { formatTime } from '../../dates';
import { Warning } from '../../ServerBanner';
import { HaLogin } from './HaLogin';
import { HaPicker } from './HaPicker';
import { TriggerButtonsEditor } from './TriggerButtonsEditor';
import { useHaLists } from './useHaLists';
import { useHaApi } from '../../context';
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
  /** TRAINING's REST ALARM and ALARM STOPS AFTER as edited (the Speaker plays that sound that long); none: as saved. */
  training?: Pick<TrainingSettings, 'restAlarm' | 'restAlarmStopS'>;
  className?: string;
}

export function HomeAssistantSection({
  change,
  onChange,
  triggers,
  onTriggersChange,
  training,
  className,
}: HomeAssistantSectionProps) {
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
          <RestAlarm draft={draft} set={set} training={training ?? snapshot.settings} on={connected} />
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
function alarmLine(draft: HaSettings, sound: RestAlarmSound, connected: boolean): { text: string; warn: boolean } {
  if (draft.haRestAlarm !== 'off' && !connected) return { text: words.restAlarmNotConnected, warn: false };
  if (draft.haRestAlarm === 'notify') {
    return draft.notifyAction
      ? { text: words.restAlarmNotify(notifyLabel(draft.notifyAction)), warn: false }
      : { text: words.pickNotify, warn: true };
  }
  if (draft.haRestAlarm === 'speaker') {
    if (!draft.mediaPlayer) return { text: words.pickPlayer, warn: true };
    if (sound === 'off') return { text: words.pickSound, warn: true };
    return { text: words.restAlarmSpeaker(draft.mediaPlayer.name), warn: false };
  }
  return { text: words.restAlarmOff, warn: false };
}

/** The longest ring, for Never (ALARM STOPS AFTER): the server's sound files ring 1–30 s. */
const LONGEST_RING_S = 30;

/** SEND TEST's answer, for the choices it was sent with (`key`): a change since hides it. */
type TestSaid = { key: string; text: string; warn: boolean };

/** What SEND TEST says when the server refused it. */
function testFailure(error: unknown): { text: string; warn: boolean } {
  const code = error instanceof ApiError ? error.code : 'offline';
  if (code === 'ha_logged_out') return { text: words.logInFirst, warn: false };
  if (code === 'ha_unreachable') return { text: words.cantReach, warn: true };
  if (code === 'rate_limited') return { text: words.testTooSoon, warn: false };
  if (code === 'no_public_url') return { text: words.testNoPublicUrl, warn: true };
  if (code === 'offline') return { text: copy.mediaBar.serverAway, warn: true };
  return { text: words.testNotRun, warn: true };
}

/**
 * REST ALARM ON HOME ASSISTANT (plan 6c's `ha_rest_alarm`, GLOSSARY "Rest alarm on Home Assistant"): what Home
 * Assistant does when a rest on the device runs out. SPEAKER plays TRAINING's REST ALARM sound on the MEDIA PLAYER;
 * SEND TEST plays it there now, through the server's login (the choices as edited, saved or not).
 */
function RestAlarm({
  draft,
  set,
  training,
  on,
}: {
  draft: HaSettings;
  set: (change: HaSettingsChange) => void;
  training: Pick<TrainingSettings, 'restAlarm' | 'restAlarmStopS'>;
  on: boolean;
}) {
  const ha = useHaApi();
  const [sendingKey, setSendingKey] = useState<string | null>(null);
  const [said, setSaid] = useState<TestSaid | null>(null);
  const sound = training.restAlarm;
  const line = alarmLine(draft, sound, on);
  const player = draft.mediaPlayer;
  const canTest = draft.haRestAlarm === 'speaker' && on && !line.warn && player !== null && sound !== 'off';
  const testKey = `${draft.haRestAlarm} ${player?.entityId ?? ''} ${sound} ${training.restAlarmStopS} ${on}`;
  const sending = sendingKey === testKey;
  const shown = said?.key === testKey ? said : null;
  const sendTest = () => {
    if (!player || sound === 'off') return;
    const key = testKey;
    setSendingKey(key);
    setSaid(null);
    const seconds = training.restAlarmStopS > 0 ? training.restAlarmStopS : LONGEST_RING_S;
    const done = (answer: Omit<TestSaid, 'key'>) => {
      setSendingKey((now) => (now === key ? null : now));
      setSaid({ key, ...answer });
    };
    ha.restAlarmTest({ entity_id: player.entityId, sound, seconds }).then(
      () => done({ text: words.testSent(player.name), warn: false }),
      (error: unknown) => done(testFailure(error)),
    );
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
          onValueChange={(haRestAlarm) => set({ haRestAlarm })}
        />
        {line.warn ? (
          <Warning>{line.text}</Warning>
        ) : (
          <SbText variant="body" tone="description">
            {line.text}
          </SbText>
        )}
      </SbBox>
      {canTest && player && (
        <SbBox direction="column" gap="2xs" align="start">
          <SbButton
            label={words.sendTest}
            ariaLabel={words.sendTestLabel(copy.settings.alarms[sound], player.name)}
            loading={sending}
            onClick={sendTest}
          />
          {shown &&
            (shown.warn ? (
              <Warning>{shown.text}</Warning>
            ) : (
              <SbText variant="body" tone="description" aria-live="polite">
                {shown.text}
              </SbText>
            ))}
        </SbBox>
      )}
    </SbBox>
  );
}
