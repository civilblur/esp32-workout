/**
 * TRIGGER BUTTONS (`WebSettings.dc.html`): one `trigger` record a row, edited in place as EQUIPMENT's rows: LABEL (16
 * characters at most), RUNS (Home Assistant's scripts, scenes, automations and buttons), WORKOUT MUSIC (one at most),
 * × (the hidden flag on SAVE). ADD TRIGGER BUTTON adds an empty row; "Play workout music when a session starts" is the
 * `ha_settings` record's.
 */
import { useId, type ReactNode } from 'react';

import { SbBox, SbButton, SbField, SbIconButton, SbRadio, SbText, useSbWidth } from '../../../ds';
import type { TriggerButton } from '../../../model/records';
import {
  addTrigger,
  draftTriggers,
  removeTrigger,
  setWorkoutMusic,
  updateTrigger,
  type TriggerEdit,
} from '../../../model/haSettings';
import { newId } from '../../../model/ids';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { HaPicker } from './HaPicker';
import type { HaList } from './useHaLists';

const words = copy.homeAssistant;

const COLUMNS = 'grid-cols-[minmax(8rem,1fr)_minmax(11rem,1.3fr)_120px_44px] gap-sb-xs';

export interface TriggerButtonsEditorProps {
  edit: TriggerEdit;
  onEditChange: (edit: TriggerEdit) => void;
  /** Home Assistant's `action` list: what RUNS offers and the names it shows. */
  list: HaList;
  /** The lists can be read now. */
  on: boolean;
  onRetry: () => void;
  autoWorkoutMusic: boolean;
  onAutoWorkoutMusicChange: (value: boolean) => void;
}

export function TriggerButtonsEditor({
  edit,
  onEditChange,
  list,
  on,
  onRetry,
  autoWorkoutMusic,
  onAutoWorkoutMusicChange,
}: TriggerButtonsEditorProps) {
  const snapshot = useSnapshot();
  const phone = useSbWidth() === 'phone';
  const autoId = useId();
  const rows = draftTriggers(snapshot, edit);
  const nameOf = (entityId: string) =>
    (list.phase === 'loaded' ? list.options.find((o) => o.entity_id === entityId)?.name : undefined) ?? entityId;

  return (
    <SbBox direction="column" gap="xs" className="border-t border-sb-outline pt-sb-sm">
      <SbText variant="label" tone="description">
        {words.triggers}
      </SbText>
      {!phone && (
        <SbBox aria-hidden className={`grid border-b border-sb-outline pb-sb-xs ${COLUMNS}`}>
          <SbText variant="label" tone="description">
            {words.label}
          </SbText>
          <SbText variant="label" tone="description">
            {words.runs}
          </SbText>
          <SbText variant="label" tone="description">
            {words.workoutMusic}
          </SbText>
        </SbBox>
      )}
      <SbBox as="ul" aria-label={words.triggers} className={phone ? 'border-t border-sb-outline' : undefined}>
        {rows.map((row) => (
          <Row
            key={row.id}
            row={row}
            phone={phone}
            runsName={row.entityId === '' ? '' : nameOf(row.entityId)}
            list={list}
            on={on}
            onRetry={onRetry}
            onChange={(update) => onEditChange(updateTrigger(snapshot, edit, row.id, update))}
            onWorkoutMusic={() => onEditChange(setWorkoutMusic(snapshot, edit, row.id))}
            onRemove={() => onEditChange(removeTrigger(snapshot, edit, row.id))}
          />
        ))}
      </SbBox>
      <SbBox direction="row" wrap align="center" justify="between" gap="sm" className="gap-x-sb-lg pt-sb-xs">
        <SbButton
          label={words.addTrigger}
          iconStart="plus"
          disabled={!on}
          onClick={() => onEditChange(addTrigger(snapshot, edit, newId()))}
        />
        <label htmlFor={autoId} className="flex min-h-[44px] cursor-pointer items-center gap-sb-sm">
          <input
            id={autoId}
            type="checkbox"
            className="size-[18px] shrink-0 accent-sb-accent"
            checked={autoWorkoutMusic}
            onChange={(event) => onAutoWorkoutMusicChange(event.target.checked)}
          />
          <SbText variant="body">{words.autoWorkoutMusic}</SbText>
        </label>
      </SbBox>
    </SbBox>
  );
}

interface RowProps {
  row: TriggerButton;
  phone: boolean;
  runsName: string;
  list: HaList;
  on: boolean;
  onRetry: () => void;
  onChange: (update: { label?: string; entityId?: string; name?: string }) => void;
  onWorkoutMusic: () => void;
  onRemove: () => void;
}

function Row({ row, phone, runsName, list, on, onRetry, onChange, onWorkoutMusic, onRemove }: RowProps) {
  const subject = row.label.trim() || words.newTrigger;
  const label = (
    <SbField label={words.labelOf(subject)} labelHidden>
      <SbField.Input value={row.label} onValueChange={(value) => onChange({ label: value })} />
    </SbField>
  );
  const runs = (
    <HaPicker
      label={words.whatRuns(subject)}
      labelHidden
      kind="action"
      none={false}
      value={row.entityId === '' ? null : { entityId: row.entityId, name: runsName }}
      onChange={(choice) => choice && onChange({ entityId: choice.entityId, name: choice.name })}
      list={list}
      on={on}
      onRetry={onRetry}
    />
  );
  const radio = (
    <SbRadio
      name="workout-music"
      value={row.id}
      checked={row.workoutMusic}
      onCheckedChange={onWorkoutMusic}
      label={row.workoutMusic ? words.isWorkoutMusic(subject) : words.makeWorkoutMusic(subject)}
    />
  );
  const remove = (
    <SbIconButton icon="close" tone="description" label={words.removeTrigger(subject)} onClick={onRemove} />
  );

  if (phone) {
    return (
      <SbBox as="li" direction="row" align="start" gap="xs" py="sm" className="border-b border-sb-outline">
        <SbBox direction="column" gap="xs" className="min-w-0 grow">
          <Captioned text={words.label}>{label}</Captioned>
          <Captioned text={words.runs}>{runs}</Captioned>
          <SbBox direction="row" align="center" gap="xs">
            {radio}
            <SbText variant="label" tone={row.workoutMusic ? 'accent' : 'description'} aria-hidden>
              {words.workoutMusic}
            </SbText>
          </SbBox>
        </SbBox>
        <SbBox className="mt-sb-md shrink-0">{remove}</SbBox>
      </SbBox>
    );
  }
  return (
    <SbBox as="li" className={`grid min-h-[64px] items-center border-b border-sb-outline ${COLUMNS}`}>
      {label}
      {runs}
      <SbBox>{radio}</SbBox>
      {remove}
    </SbBox>
  );
}

function Captioned({ text, children }: { text: string; children: ReactNode }) {
  return (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description" aria-hidden>
        {text}
      </SbText>
      {children}
    </SbBox>
  );
}
