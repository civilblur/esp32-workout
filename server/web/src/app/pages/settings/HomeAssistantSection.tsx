/**
 * Settings → HOME ASSISTANT (`WebSettings.dc.html`, spec 6e): the server's own login to Home Assistant (for the web
 * app only; the device keeps its own), then the choices: the `ha_settings` record and the trigger buttons, edited
 * under the page's SAVE like TRAINING (one save point per page). The lists come through the server's login.
 */
import { useEffect, useId } from 'react';

import { SbBox, SbButton, SbCard, SbCheckbox, SbStepper, SbText } from '../../../ds';
import type { HaOption } from '../../../api/types';
import {
  applyHaChange,
  mediaEntities,
  notifyName,
  readHaSettings,
  type HaSettingsChange,
  type TriggerEdit,
} from '../../../model/haSettings';
import type { EntityChoice, HaSettings } from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { useWebDimming } from '../../../model/webDimming';
import { copy } from '../../copy';
import { formatTime } from '../../dates';
import { HaLogin } from './HaLogin';
import { HaPicker } from './HaPicker';
import { TriggerButtonsEditor } from './TriggerButtonsEditor';
import type { HaLists } from './useHaLists';
import type { HaStatusState } from '../../haStatus';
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

export const notifyLabel = (id: string) => notifyName(id, words.notifyDefault);
export const notifyOptionName = (option: HaOption) => notifyLabel(option.entity_id);

/** REFERENCE MAX steps to the next 5 %, within 1–100 (the device's slider). */
const stepMax = (value: number, direction: -1 | 1) =>
  direction > 0 ? Math.min(100, Math.floor(value / 5) * 5 + 5) : Math.max(1, Math.ceil(value / 5) * 5 - 5);

export interface HomeAssistantSectionProps {
  change: HaSettingsChange;
  onChange: (change: HaSettingsChange) => void;
  triggers: TriggerEdit;
  onTriggersChange: (edit: TriggerEdit) => void;
  /** Home Assistant's status and picker lists, read by the page (REST ALARM's pickers share them). */
  status: HaStatusState;
  lists: HaLists;
  className?: string;
}

export function HomeAssistantSection({
  change,
  onChange,
  triggers,
  onTriggersChange,
  status,
  lists,
  className,
}: HomeAssistantSectionProps) {
  const snapshot = useSnapshot();
  useScrolledToOnArrival();
  const reply = status.reply;
  const connected = reply?.status === 'connected';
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

  type PickerField =
    | 'mediaPlayer'
    | 'mediaControl'
    | 'mediaVolume'
    | 'mediaVolumeLevel'
    | 'referenceLight'
    | 'presenceSensor';
  const isMediaLayer = (field: PickerField) =>
    field === 'mediaControl' || field === 'mediaVolume' || field === 'mediaVolumeLevel';
  // No media player: no music controls, so PLAYBACK CONTROL, VOLUME CONTROL and VOLUME LEVEL read None and are off
  // (what is stored stays, for when one is picked).
  const isControlOff = (field: PickerField) => isMediaLayer(field) && mediaEntities(draft) === null;
  const sameAs = (field: PickerField) =>
    field === 'mediaVolumeLevel'
      ? sameAsVolume(draft)
      : isMediaLayer(field)
        ? sameAsPlayer(draft.mediaPlayer)
        : field === 'referenceLight'
          ? { noneLabel: words.lightOff }
          : {};
  // No relative brightness light: LIGHT'S STRONGEST and THIS SCREEN have nothing to follow (UX review 2026-12-30).
  const hasLight = draft.referenceLight !== null;
  const picker = (label: string, kind: 'media_player' | 'light' | 'presence', field: PickerField) => (
    <HaPicker
      label={label}
      kind={kind}
      value={isControlOff(field) ? null : draft[field]}
      onChange={(value) => set({ [field]: value })}
      list={lists.lists[kind]}
      on={connected && !isControlOff(field)}
      onRetry={() => lists.reload(kind)}
      {...sameAs(field)}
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
          {/* MEDIA: the media entities (owner 2026-12-29) in their order, the player pair over the volume pair (the
              board's PLAYER and VOLUME): two columns from 32rem, one below. */}
          <SbText variant="label" tone="description">
            {words.media}
          </SbText>
          <SbBox className="grid grid-cols-1 gap-sb-lg sm:grid-cols-2">
            {picker(words.mediaPlayer, 'media_player', 'mediaPlayer')}
            {picker(words.mediaControl, 'media_player', 'mediaControl')}
            {picker(words.mediaVolume, 'media_player', 'mediaVolume')}
            {picker(words.mediaVolumeLevel, 'media_player', 'mediaVolumeLevel')}
          </SbBox>
          {/* SCREEN: what the screens follow (GLOSSARY "Relative brightness", "Presence sensor"), and this browser's own
              dimming (GLOSSARY "Web relative brightness": at once, no part of SAVE). */}
          <SbText variant="label" tone="description" className="border-t border-sb-outline pt-sb-sm">
            {words.screen}
          </SbText>
          <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(15rem,1fr))] gap-sb-lg">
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
                disabled={!hasLight}
              />
            </SbBox>
            {picker(words.presenceSensor, 'presence', 'presenceSensor')}
            <ThisScreen hasLight={hasLight} />
          </SbBox>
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

/** THIS SCREEN: GLOSSARY "Web relative brightness", this browser's, at once; off while no light is chosen. */
function ThisScreen({ hasLight }: { hasLight: boolean }) {
  const [on, setOn] = useWebDimming();
  const noteId = useId();
  return (
    <SbBox direction="column" gap="2xs" justify="end">
      <SbText variant="label" tone="description" aria-hidden>
        {words.thisScreen}
      </SbText>
      <SbBox direction="row" align="center" className="min-h-11">
        <SbCheckbox
          label={words.dimWithLight}
          checked={on}
          onCheckedChange={setOn}
          disabled={!hasLight}
          aria-describedby={noteId}
        />
      </SbBox>
      <SbText id={noteId} variant="body" tone="description">
        {words.thisBrowserOnly}
      </SbText>
    </SbBox>
  );
}

/**
 * An empty Playback control, Volume control or Alarm speaker (GLOSSARY "Same as media player"): its pinned first item
 * says it stands for the media player and names it; with no media player it is None.
 */
export function sameAsPlayer(player: EntityChoice | null) {
  return player
    ? { noneLabel: words.sameAsPlayer, noneDescription: player.name }
    : { noneLabel: words.none, noneDescription: words.noPlayerSet };
}

/**
 * An empty Volume level (GLOSSARY "Same as volume control"): its pinned first item stands for the volume control, its
 * second line the entity that is now (the Volume control's name, else the Media player's); no media player: None.
 */
function sameAsVolume(draft: HaSettings) {
  const player = draft.mediaPlayer;
  if (!player) return sameAsPlayer(null);
  return { noneLabel: words.sameAsVolume, noneDescription: (draft.mediaVolume ?? player).name };
}
