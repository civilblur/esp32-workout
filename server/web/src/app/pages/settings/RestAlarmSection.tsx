/**
 * Settings → REST ALARM (`WebSettings.dc.html`; owner 2026-12-29: notify, speakers and light were "quite mixed up"):
 * everything of a rest's end in one card. The sound and ALARM STOPS AFTER (the `settings` record, moved from
 * TRAINING), then what Home Assistant does (the `ha_settings` record's `ha_rest_alarm`) with its target beside it:
 * NOTIFY ACTION for NOTIFY, ALARM SPEAKERS for SPEAKER (and SEND TEST). One SAVE for the page, as before.
 */
import { useEffect, useRef, useState, type ReactNode } from 'react';

import { SbBox, SbButton, SbCard, SbSegmented, SbText } from '../../../ds';
import { ApiError } from '../../../api/client';
import { alarmSpeakers, applyHaChange, readHaSettings, type HaSettingsChange } from '../../../model/haSettings';
import {
  HA_REST_ALARMS,
  MAX_ALARM_SPEAKERS,
  type HaRestAlarm,
  type HaSettings,
  type RestAlarm as RestAlarmSound,
  type TrainingSettings,
} from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { useHaApi } from '../../context';
import type { HaStatusState } from '../../haStatus';
import { Warning } from '../../ServerBanner';
import { HaPicker, HaSeveralPicker, sortedNames } from './HaPicker';
import { notifyLabel, notifyOptionName, sameAsPlayer } from './HomeAssistantSection';
import { AlarmStopRow, RestAlarmRow } from './RestAlarmRow';
import { testRingS } from './sounds';
import type { HaLists } from './useHaLists';

const words = copy.homeAssistant;

export interface RestAlarmSectionProps {
  /** The `settings` record as edited (SOUND, ALARM STOPS AFTER). */
  training: TrainingSettings;
  onTrainingChange: (draft: TrainingSettings) => void;
  /** HOME ASSISTANT's choices as changed (the page's one `ha_settings` change). */
  change: HaSettingsChange;
  onChange: (change: HaSettingsChange) => void;
  status: HaStatusState;
  lists: HaLists;
  className?: string;
}

export function RestAlarmSection({
  training,
  onTrainingChange,
  change,
  onChange,
  status,
  lists,
  className,
}: RestAlarmSectionProps) {
  const snapshot = useSnapshot();
  const connected = status.reply?.status === 'connected';
  const draft = applyHaChange(readHaSettings(snapshot), change);
  const set = (next: HaSettingsChange) => onChange({ ...change, ...next });
  return (
    <SbCard title={copy.settings.restAlarm} className={className}>
      <SbBox direction="column" gap="md">
        <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(15rem,1fr))] gap-sb-lg">
          <RestAlarmRow
            value={training.restAlarm}
            onChange={(restAlarm) => onTrainingChange({ ...training, restAlarm })}
          />
          <AlarmStopRow
            value={training.restAlarmStopS}
            onChange={(restAlarmStopS) => onTrainingChange({ ...training, restAlarmStopS })}
          />
        </SbBox>
        <SbBox direction="column" gap="md" className="border-t border-sb-outline pt-sb-sm">
          <RestAlarm
            draft={draft}
            set={set}
            training={training}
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
            notifyPicker={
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
            }
          />
        </SbBox>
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
 * Assistant does when a rest on the device runs out. NOTIFY sends to the NOTIFY ACTION, picked beside it; SPEAKER plays
 * the card's SOUND on the ALARM SPEAKER (else the MEDIA PLAYER; GLOSSARY "Alarm speaker"), picked beside it; SEND TEST plays it there now, through the
 * server's login (the choices as edited, saved or not).
 */
function RestAlarm({
  draft,
  set,
  training,
  on,
  speakerPicker,
  notifyPicker,
}: {
  draft: HaSettings;
  set: (change: HaSettingsChange) => void;
  training: Pick<TrainingSettings, 'restAlarm' | 'restAlarmStopS'>;
  on: boolean;
  /** ALARM SPEAKER's picker: shown with SPEAKER, the line under it (it says what the picker decides). */
  speakerPicker: ReactNode;
  /** NOTIFY ACTION's picker (owner 2026-12-29: only this alarm uses it): shown with NOTIFY, the line under it. */
  notifyPicker: ReactNode;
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
  const isNotify = draft.haRestAlarm === 'notify';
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
        {!isSpeaker && !isNotify && lineText}
      </SbBox>
      {isNotify && (
        <SbBox direction="column" gap="2xs">
          {notifyPicker}
          {lineText}
        </SbBox>
      )}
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
