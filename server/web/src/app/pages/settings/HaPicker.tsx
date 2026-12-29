/**
 * A Home Assistant choice (`WebSettings.dc.html`'s pickers): Home Assistant's name in the field, a type-to-filter list
 * with NONE first and the rest by name, each row's entity id under its name and its state at its end. While the lists
 * can't be read it shows the stored name and opens nothing.
 */
import { useState } from 'react';

import { SbField, SbSelect, type SbOptionItem } from '../../../ds';
import type { HaOption, HaOptionKind } from '../../../api/types';
import type { EntityChoice } from '../../../model/records';
import { copy } from '../../copy';
import { listLine } from './haText';
import type { HaList } from './useHaLists';

const words = copy.homeAssistant;

type PlayerKind = keyof typeof words.playerKinds;
const playerKinds: SbOptionItem[] = (Object.keys(words.playerKinds) as PlayerKind[]).map((kind) => ({
  value: kind,
  label: words.playerKinds[kind],
}));

/** The media player list's ALL / ACTIVE / AVAILABLE (6c's EntityPicker): playing; anything but unavailable. */
function inPlayerKind(kind: PlayerKind, state: string | null): boolean {
  if (kind === 'active') return state === 'playing';
  if (kind === 'available') return state !== 'unavailable';
  return true;
}

/** Home Assistant's state in the copy table's words; a presence sensor's on and off say who is there. */
function stateText(kind: HaOptionKind, state: string | null): string | undefined {
  if (state === null) return undefined;
  if (kind === 'presence' && state in words.presenceStates) return words.presenceStates[state];
  return words.states[state];
}

export interface HaPickerProps {
  label: string;
  /** The label is read out only (a table's column caption shows it). */
  labelHidden?: boolean;
  kind: HaOptionKind;
  value: EntityChoice | null;
  onChange: (value: EntityChoice | null) => void;
  list: HaList;
  /** The lists can be read now; else the field shows the stored name and opens nothing. */
  on: boolean;
  onRetry: () => void;
  /** NONE pinned first. */
  none?: boolean;
  /** The pinned first item's words in place of None (Same as media player), and its second line. */
  noneLabel?: string;
  noneDescription?: string;
  /** The name a row and the field show (a notify action's comes from its id). */
  nameOf?: (option: HaOption) => string;
  /** A dim line under the field. */
  description?: string;
  /** Shown dim in the field while nothing is chosen. */
  placeholder?: string;
  /** The id of a line elsewhere that describes the field (a row's own line). */
  describedBy?: string;
}

export function HaPicker({
  label,
  labelHidden,
  kind,
  value,
  onChange,
  list,
  on,
  onRetry,
  none = true,
  noneLabel = words.none,
  noneDescription,
  nameOf = (option) => option.name,
  description,
  placeholder,
  describedBy,
}: HaPickerProps) {
  const [playerKind, setPlayerKind] = useState<PlayerKind>('all');
  const loaded = on && list.phase === 'loaded' ? list.options : [];
  const filtered = kind === 'media_player' ? loaded.filter((o) => inPlayerKind(playerKind, o.state)) : loaded;
  // By the name shown (a notify action's is not the server's), then the entity id.
  const rows: SbOptionItem[] = filtered
    .map((option) => ({
      value: option.entity_id,
      label: nameOf(option),
      description: option.entity_id,
      end: stateText(kind, option.state),
    }))
    .sort((a, b) => a.label.localeCompare(b.label, 'en', { sensitivity: 'base' }) || a.value.localeCompare(b.value));
  // The stored choice, as the record names it, where the list doesn't hold it (or isn't read).
  const stored =
    value && !loaded.some((o) => o.entity_id === value.entityId) && playerKind !== 'active'
      ? [{ value: value.entityId, label: value.name, description: value.entityId }]
      : [];
  // NONE is in no kind: it shows only with ALL.
  // Pinned: it stays beside a notice, so a stored choice can be cleared while the list can't be read.
  const lead =
    none && playerKind === 'all'
      ? [{ value: '', label: noneLabel, pinned: true, ...(noneDescription ? { description: noneDescription } : {}) }]
      : [];
  const options = [...lead, ...rows, ...stored];

  const failure = list.phase === 'failed' ? listLine(list.code) : null;
  const emptyList = list.phase === 'loaded' && list.options.length === 0;
  const notice = failure?.text ?? (emptyList ? words.empty : undefined);

  const pick = (id: string) => {
    if (id === '') return onChange(null);
    const option = loaded.find((o) => o.entity_id === id);
    onChange(option ? { entityId: id, name: nameOf(option) } : value);
  };

  return (
    <SbField label={label} labelHidden={labelHidden} description={description}>
      <SbSelect
        filterable
        disabled={!on}
        placeholder={placeholder}
        aria-describedby={describedBy}
        value={value?.entityId ?? ''}
        options={options}
        onValueChange={pick}
        loading={on && list.phase === 'loading'}
        notice={notice}
        noticeTone={failure?.warn ? 'warning' : 'description'}
        noticeActionLabel={failure?.retry ? words.tryAgain : undefined}
        onNoticeAction={onRetry}
        {...(kind === 'media_player' && loaded.length > 0
          ? {
              segmentOptions: playerKinds,
              segmentValue: playerKind,
              segmentLabel: words.kinds,
              onSegmentValueChange: (next: string) => setPlayerKind(next as PlayerKind),
            }
          : {})}
      />
    </SbField>
  );
}
