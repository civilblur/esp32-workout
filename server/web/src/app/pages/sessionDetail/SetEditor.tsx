/** One set's correction (`WebSessionDetail.dc.html`, state edit): WEIGHT, REPS and what was logged. */
import { useId, useLayoutEffect, useRef } from 'react';

import { SbBox, SbButton, SbCard, SbHeading, SbStepper, SbText } from '../../../ds';
import { formatKg, parseKg } from '../../../model/kg';
import type { Exercise, LoggedSet } from '../../../model/records';
import { MAX_REPS, MAX_WEIGHT_G, WEIGHT_STEP_G } from '../../../model/session';
import { copy } from '../../copy';
import { formatTime } from '../../dates';

const words = copy.session;

/** A set's weight and reps as the list and LOGGED say them: a dumbbell's per dumbbell, as Stats' KG EACH (walk F14). */
export function setDetail(exercise: Exercise | null | undefined, set: Pick<LoggedSet, 'weightG' | 'reps'>): string {
  const kg = formatKg(set.weightG);
  return exercise?.equipment === 'dumbbell' ? copy.sessionDetail.setDetailEach(kg, set.reps) : words.setDetail(kg, set.reps);
}

export interface SetNumbers {
  weightG: number;
  reps: number;
}

interface FieldsProps {
  /** The set as logged. */
  set: LoggedSet;
  /** The set's exercise, for its unit: a dumbbell's weight is per dumbbell. */
  exercise: Exercise | null | undefined;
  draft: SetNumbers;
  onChange: (draft: SetNumbers) => void;
}

export function SetFields({ set, exercise, draft, onChange }: FieldsProps) {
  const weightId = useId();
  const repsId = useId();
  const weight = exercise?.equipment === 'dumbbell' ? copy.sessionDetail.weightEach : words.weight;
  return (
    <>
      <div className="grid grid-cols-[minmax(0,1fr)_auto] items-center gap-x-sb-xs gap-y-sb-sm">
        <SbText id={weightId} variant="label" tone="description">
          {weight}
        </SbText>
        <SbStepper
          label={weight}
          aria-labelledby={weightId}
          size="xl"
          value={draft.weightG}
          onValueChange={(weightG) => onChange({ ...draft, weightG })}
          min={0}
          max={MAX_WEIGHT_G}
          step={WEIGHT_STEP_G}
          format={formatKg}
          parse={parseKg}
          unit={words.kg}
          lessLabel={words.lowerWeight}
          moreLabel={words.raiseWeight}
          className="w-52"
        />
        <SbText id={repsId} variant="label" tone="description">
          {words.reps}
        </SbText>
        <SbStepper
          label={words.reps}
          aria-labelledby={repsId}
          size="xl"
          value={draft.reps}
          onValueChange={(reps) => onChange({ ...draft, reps })}
          min={0}
          max={MAX_REPS}
          lessLabel={words.fewerReps}
          moreLabel={words.moreReps}
          className="w-52"
        />
      </div>
      <SbBox direction="column" gap="2xs">
        <SbText variant="label" tone="description">
          {copy.sessionDetail.logged}
        </SbText>
        <SbText variant="body" className="tabular-nums">
          {copy.sessionDetail.loggedAt(setDetail(exercise, set), formatTime(set.loggedAtMs))}
        </SbText>
      </SbBox>
    </>
  );
}

interface FootProps {
  dirty: boolean;
  saving: boolean;
  /** A hidden set takes no correction: it is UNHIDE first. */
  hidden: boolean;
  onSave: () => void;
}

/** "Unsaved changes" and SAVE: in the editor's foot, and in the panel's. */
export function SetSave({ dirty, saving, hidden, onSave }: FootProps) {
  return (
    <SbBox direction="row" gap="md" align="center" justify="end" wrap>
      <SbText variant="body" tone="description" role="status">
        {dirty ? copy.unsaved : ''}
      </SbText>
      <SbButton label={copy.save} variant="primary" disabled={!dirty || hidden} loading={saving} onClick={onSave} />
    </SbBox>
  );
}

interface EditorProps extends FieldsProps, FootProps {
  /** The exercise's name. */
  name: string;
  /** The set's number as the list shows it. */
  number: number;
}

/** Beside the list: a card. */
export function SetEditorCard({ name, number, ...rest }: EditorProps) {
  const titleId = useId();
  return (
    <SbCard aria-labelledby={titleId}>
      <SbBox direction="column" gap="2xs">
        <SbText variant="label" tone="accent">
          {words.setExtra(number)}
        </SbText>
        <SbHeading level={2} variant="title" id={titleId}>
          {name}
        </SbHeading>
      </SbBox>
      <SetFields {...rest} />
      <div className="border-t border-sb-outline pt-sb-md">
        <SetSave {...rest} />
      </div>
    </SbCard>
  );
}

/** Below 900 px: the page's sub-view. The page's heading names the exercise to a screen reader. */
export function SetEditorView({ name, number, ...rest }: EditorProps) {
  // The tapped row is gone: the focus comes here.
  const root = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => {
    root.current?.focus({ preventScroll: true });
    // A sub-view starts at its top (jsdom has no scrolling).
    root.current?.scrollIntoView?.({ block: 'nearest' });
  }, []);
  return (
    <SbBox ref={root} tabIndex={-1} direction="column" gap="lg" className="outline-none">
      <SbBox direction="column" gap="2xs">
        <SbText variant="label" tone="accent">
          {words.setExtra(number)}
        </SbText>
        <SbText variant="headline" aria-hidden="true" className="wrap-anywhere">
          {name}
        </SbText>
      </SbBox>
      <SetFields {...rest} />
      <div className="border-t border-sb-outline pt-sb-md">
        <SetSave {...rest} />
      </div>
    </SbBox>
  );
}
