// What a select's list may carry around its rows: the search field and the segments above them, the notice under them.
import type { KeyboardEvent, Ref } from 'react';
import { useSbMessages } from '../../foundation/SbProvider';
import type { SbTone } from '../../foundation/types';
import { SbBox } from '../SbBox';
import { SbButton } from '../SbButton';
import type { SbOptionItem } from '../SbField';
import { SbIcon } from '../SbIcon';
import { SbSegmented } from '../SbSegmented';
import { SbText } from '../SbText';

export interface ListHeadProps {
  /** With it, the search field: its input, the text in it, its keys. */
  search?: {
    listId: string;
    activeId: string | undefined;
    value: string;
    onValueChange: (value: string) => void;
    onKeyDown: (event: KeyboardEvent<HTMLInputElement>) => void;
  };
  /** The search field's input. */
  searchRef?: Ref<HTMLInputElement>;
  /** With them, the segments under it. */
  segments?: { label: string; value: string; options: SbOptionItem[]; onValueChange: (value: string) => void };
  /** A line under them (why some rows are off). */
  note?: string;
}

/** The search field (a combobox over the rows: the arrows move in them from here) and the segments. */
export function ListHead({ search, searchRef, segments, note }: ListHeadProps) {
  const messages = useSbMessages();
  if (!search && !segments && !note) return null;
  return (
    <SbBox direction="column" gap="xs" p="xs" data-part="head">
      {search && (
        <label data-part="search">
          <SbIcon name="search" size="sm" />
          <input
            ref={searchRef}
            type="search"
            role="combobox"
            aria-label={messages.select.search}
            placeholder={messages.select.search}
            aria-expanded="true"
            aria-controls={search.listId}
            aria-autocomplete="list"
            aria-activedescendant={search.activeId}
            autoComplete="off"
            value={search.value}
            onChange={(event) => search.onValueChange(event.target.value)}
            onKeyDown={search.onKeyDown}
          />
        </label>
      )}
      {segments && (
        <SbSegmented
          label={segments.label}
          width="full"
          value={segments.value}
          options={segments.options}
          onValueChange={segments.onValueChange}
        />
      )}
      {note && (
        <SbText variant="body" tone="description" role="status" data-part="note">
          {note}
        </SbText>
      )}
    </SbBox>
  );
}

export interface ListNoticeProps {
  text: string;
  tone: Extract<SbTone, 'description' | 'warning'>;
  /** A button under the line. */
  action?: { label: string; onClick: () => void };
}

/** A line in place of the rows (loading, nothing matches, the app's own), and its button. */
export function ListNotice({ text, tone, action }: ListNoticeProps) {
  return (
    <SbBox direction="column" gap="xs" align="start" p="sm" data-part="notice">
      <SbText variant="body" tone={tone}>
        {text}
      </SbText>
      {action && <SbButton label={action.label} onClick={action.onClick} />}
    </SbBox>
  );
}
