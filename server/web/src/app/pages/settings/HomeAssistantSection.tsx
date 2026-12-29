/**
 * Settings → HOME ASSISTANT (`WebSettings.dc.html`, spec 6e): the server's own login to Home Assistant (for the web
 * app only; the device keeps its own), then the choices: the `ha_settings` record and the trigger buttons, edited
 * under the page's SAVE like TRAINING (one save point per page). The lists come through the server's login.
 */
import { useEffect, useRef, useState, type ReactNode } from 'react';

import { SbBox, SbButton, SbCard, SbSegmented, SbStepper, SbText } from '../../../ds';
import { ApiError } from '../../../api/client';
import type { HaOption } from '../../../api/types';
import {
  alarmSpeakers,
  applyHaChange,
  mediaEntities,
  notifyName,
  readHaSettings,
  type HaSettingsChange,
  type TriggerEdit,
} from '../../../model/haSettings';
import {
  HA_REST_ALARMS,
  MAX_ALARM_SPEAKERS,
  type EntityChoice,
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
import { HaPicker, HaSeveralPicker, sortedNames } from './HaPicker';
import { TriggerButtonsEditor } from './TriggerButtonsEditor';
import { useHaLists } from './useHaLists';
import { useHaApi } from '../../context';
import { useHaStatus } from '../../haStatus';
import { hrefOf, useHash } from '../../router';
import { testRingS } from './sounds';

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

  type PickerField = 'mediaPlayer' | 'mediaControl' | 'mediaVolume' | 'referenceLight' | 'presenceSensor';
  // No media player: no music controls, so PLAYBACK CONTROL and VOLUME CONTROL read None and are off (what is
  // stored stays, for when one is picked).
  const isControlOff = (field: PickerField) =>
    (field === 'mediaControl' || field === 'mediaVolume') && mediaEntities(draft) === null;
  const picker = (label: string, kind: 'media_player' | 'light' | 'presence', field: PickerField) => (
    <HaPicker
      label={label}
      kind={kind}
      value={isControlOff(field) ? null : draft[field]}
      onChange={(value) => set({ [field]: value })}
      list={lists.lists[kind]}
      on={connected && !isControlOff(field)}
      onRetry={() => lists.reload(kind)}
      {...(field === 'mediaControl' || field === 'mediaVolume' ? sameAsPlayer(draft.mediaPlayer) : {})}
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
          {/* The media entities (owner 2026-12-29) on a row of their own, in their order, at every width. */}
          <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(15rem,1fr))] gap-sb-lg border-b border-sb-outline pb-sb-lg">
            {picker(words.mediaPlayer, 'media_player', 'mediaPlayer')}
            {picker(words.mediaControl, 'media_player', 'mediaControl')}
            {picker(words.mediaVolume, 'media_player', 'mediaVolume')}
          </SbBox>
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
          <RestAlarm
            draft={draft}
            set={set}
            training={training ?? snapshot.settings}
            on={connected}
            speakerPicker={
              <HaSeveralPicker
                label={words.alarmSpeakers}
                value={draft.restAlarmSpeakers}
                onChange={(restAlarmSpeakers) => set({ restAlarmSpeakers })}
                list={lists.lists.media_player}
                on={connected}
                onRetry={() => lists.reload('media_player')}
                max={MAX_ALARM_SPEAKERS}
                {...sameAsPlayer(draft.mediaPlayer)}
              />
            }
          />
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

/**
 * An empty Playback control, Volume control or Alarm speaker (GLOSSARY "Same as media player"): its pinned first item
 * says it stands for the media player and names it; with no media player it is None.
 */
function sameAsPlayer(player: EntityChoice | null) {
  return player
    ? { noneLabel: words.sameAsPlayer, noneDescription: player.name }
    : { noneLabel: words.none, noneDescription: words.noPlayerSet };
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
    const speakers = alarmSpeakers(draft);
    if (speakers.length === 0) return { text: words.pickSpeaker, warn: true };
    if (sound === 'off') return { text: words.pickSound, warn: true };
    return { text: words.restAlarmSpeaker(sortedNames(speakers)), warn: false };
  }
  return { text: words.restAlarmOff, warn: false };
}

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
 * Assistant does when a rest on the device runs out. SPEAKER plays TRAINING's REST ALARM sound on the ALARM SPEAKER
 * (else the MEDIA PLAYER; GLOSSARY "Alarm speaker"), picked beside it; SEND TEST plays it there now, through the
 * server's login (the choices as edited, saved or not).
 */
function RestAlarm({
  draft,
  set,
  training,
  on,
  speakerPicker,
}: {
  draft: HaSettings;
  set: (change: HaSettingsChange) => void;
  training: Pick<TrainingSettings, 'restAlarm' | 'restAlarmStopS'>;
  on: boolean;
  /** ALARM SPEAKER's picker: shown with SPEAKER, the line under it (it says what the picker decides). */
  speakerPicker: ReactNode;
}) {
  const ha = useHaApi();
  const [sendingKey, setSendingKey] = useState<string | null>(null);
  const [said, setSaid] = useState<TestSaid | null>(null);
  // GLOSSARY "Stop test": the test whose sound rings now (STOP TEST), until its 3 s are over (testRingS). Its own
  // speakers: an edit meanwhile never hides STOP TEST while the sound still rings (UX review 2026-12-29).
  const [playing, setPlaying] = useState<{ ids: string[]; names: string; count: number } | null>(null);
  const [stopping, setStopping] = useState(false);
  const [stopFailed, setStopFailed] = useState<Omit<TestSaid, 'key'> | null>(null);
  const ringTimer = useRef<ReturnType<typeof setTimeout> | null>(null);
  useEffect(
    () => () => {
      if (ringTimer.current !== null) clearTimeout(ringTimer.current);
    },
    [],
  );
  const sound = training.restAlarm;
  const line = alarmLine(draft, sound, on);
  const speakers = alarmSpeakers(draft);
  const names = sortedNames(speakers);
  const ids = speakers.map((speaker) => speaker.entityId);
  const isSpeaker = draft.haRestAlarm === 'speaker';
  const canTest = isSpeaker && on && !line.warn && speakers.length > 0 && sound !== 'off';
  const testKey = `${draft.haRestAlarm} ${ids.join(',')} ${sound} ${training.restAlarmStopS} ${on}`;
  const sending = sendingKey === testKey;
  const shown = playing ? null : said?.key === testKey ? said : null;
  const lineText = line.warn ? (
    <Warning>{line.text}</Warning>
  ) : (
    <SbText variant="body" tone="description">
      {line.text}
    </SbText>
  );
  const endRing = () => {
    if (ringTimer.current !== null) clearTimeout(ringTimer.current);
    ringTimer.current = null;
    setPlaying(null);
    setStopFailed(null);
  };
  const sendTest = () => {
    if (speakers.length === 0 || sound === 'off') return;
    const key = testKey;
    const test = { ids, names, count: speakers.length };
    setSendingKey(key);
    setSaid(null);
    endRing();
    const seconds = testRingS(training.restAlarmStopS); // a short test, not ALARM STOPS AFTER (owner 2026-12-29)
    const done = (answer: Omit<TestSaid, 'key'>) => {
      setSendingKey((now) => (now === key ? null : now));
      setSaid({ key, ...answer });
    };
    ha.restAlarmTest({ entity_ids: ids, sound, seconds }).then(
      () => {
        // It rings for `seconds` from the answer: STOP TEST until then, then Sent to ….
        setSendingKey((now) => (now === key ? null : now));
        setSaid(null);
        setPlaying(test);
        ringTimer.current = setTimeout(() => {
          ringTimer.current = null;
          setPlaying(null);
          setSaid({ key, text: words.testSent(test.names, test.count), warn: false });
        }, seconds * 1000);
      },
      (error: unknown) => done(testFailure(error)),
    );
  };
  const stopTest = () => {
    if (!playing) return;
    const key = testKey;
    setStopping(true);
    ha.restAlarmTestStop({ entity_ids: playing.ids }).then(
      () => {
        setStopping(false);
        endRing();
        setSaid({ key, text: words.testStopped, warn: false });
      },
      (error: unknown) => {
        // The sound may still ring: STOP TEST stays until its time is up, the reason under it.
        setStopping(false);
        setStopFailed(testFailure(error));
      },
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
        {!isSpeaker && lineText}
      </SbBox>
      {isSpeaker && (
        <SbBox direction="column" gap="2xs">
          {speakerPicker}
          {lineText}
          {(canTest || playing) && (
            <SbBox direction="column" gap="2xs" align="start" className="pt-sb-sm">
              {playing ? (
                <SbButton
                  variant="primary"
                  label={words.stopTest}
                  ariaLabel={words.stopTestLabel(playing.names)}
                  loading={stopping}
                  onClick={stopTest}
                />
              ) : (
                <SbButton
                  label={words.sendTest}
                  ariaLabel={words.sendTestLabel(copy.settings.alarms[sound], names)}
                  loading={sending}
                  onClick={sendTest}
                />
              )}
              {playing &&
                (stopFailed ? (
                  stopFailed.warn ? (
                    <Warning>{stopFailed.text}</Warning>
                  ) : (
                    <SbText variant="body" tone="description" aria-live="polite">
                      {stopFailed.text}
                    </SbText>
                  )
                ) : (
                  <SbText variant="body" tone="description" aria-live="polite">
                    {words.testPlaying(playing.names, playing.count)}
                  </SbText>
                ))}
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
      )}
    </SbBox>
  );
}
