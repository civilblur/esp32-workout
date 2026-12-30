/**
 * The shared form (`WebSession.dc.html`): the exercise, SET n OF m with its bars, WEIGHT and REPS, the rest block, and
 * the split LOG button whose menu undoes the exercise's last set. Wide a cut card beside the list. Below that the list
 * scrolls in the room left and the form stays under it; in a window too short for both (a phone on its side, the offline
 * banner up) they scroll as one, the form first, and LOG SET stays where it is.
 */
import { useId, useRef, type ReactNode } from 'react';

import { SbBox, SbCard, SbHeading, SbIcon, SbIconButton, SbScroll, SbSplitButton, SbStepper, SbText } from '../../../ds';
import { formatKg, parseKg } from '../../../model/kg';
import { MAX_REPS, MAX_WEIGHT_G, WEIGHT_STEP_G } from '../../../model/session';
import { copy } from '../../copy';
import { RestBlock } from './RestBlock';
import type { SessionModel } from './useSessionModel';

const words = copy.session;

/** WEIGHT as the dumbbell layer's button. */
const DUMBBELL_BUTTON = 'sb-state-layer -ms-sb-xs flex items-center gap-sb-xs justify-self-start px-sb-xs';

/** The look layers opened from the form. */
export type SessionLayer = 'howTo' | 'dumbbell';

export interface SessionFormProps {
  model: SessionModel;
  wide: boolean;
  /** Below the wide width: the session's list, which shares the room over LOG SET with the form. @default undefined */
  list?: ReactNode;
  /**
   * Below the wide width: the offline banner, inside the room over LOG SET, so its coming changes neither the room nor
   * the form. Before the list: in the tall room over it (the list gets shorter, the form stays at the foot); in the short
   * room under the form, which comes first (re-review R2). @default undefined
   */
  banner?: ReactNode;
  /** The rest alarm waits for a tap to be heard. */
  needsTap: boolean;
  /** This browser keeps no outbox: what waits goes with the tab. */
  tabOnly: boolean;
  /** The layer open over the page. */
  layer: SessionLayer | null;
  onOpenLayer: (layer: SessionLayer) => void;
}

/**
 * The list and the form share the room over LOG SET (`session-room`); under 27rem of it the form and two rows of the
 * list no longer fit.
 */
const STACK = 'flex h-full flex-col [@container_session-room_(height<27rem)]:h-auto';
/** In the short room the form goes first. */
const STACKED_FORM = 'flex flex-none flex-col p-sb-md pb-0 [@container_session-room_(height<27rem)]:-order-1';

export function SessionForm({ model, wide, list, banner, needsTap, tabOnly, layer, onOpenLayer }: SessionFormProps) {
  const titleId = useId();
  const weightId = useId();
  const repsId = useId();
  const noneId = useId();
  // The rows right over LOG SET, which its open menu covers whole: the rest block, without one REPS.
  const restRef = useRef<HTMLDivElement>(null);
  const repsRef = useRef<HTMLDivElement>(null);
  const row = model.rows[model.selected];
  const { form, setNumber, lastSet } = model;
  if (!row || !form) return null;
  const setLabel = setNumber <= row.sets ? words.setOf(setNumber, row.sets) : words.setExtra(setNumber);
  const lastDetail = lastSet && words.setDetail(formatKg(lastSet.weightG), lastSet.reps);

  const head = (
    <>
      <SbBox direction="column" gap="xs" pe={wide ? 'md' : undefined}>
        <SbBox direction="row" align="center" gap="xs">
          <SbHeading level={2} variant="headline" id={titleId} className="min-w-0 wrap-anywhere">
            {row.exercise.name}
          </SbHeading>
          <SbIconButton
            icon="note"
            iconSize="md"
            tone="description"
            label={words.howTo.open(row.exercise.name)}
            aria-haspopup="dialog"
            aria-expanded={layer === 'howTo'}
            onClick={() => onOpenLayer('howTo')}
            className="flex-none aria-expanded:bg-sb-accent-container aria-expanded:text-sb-on-accent-container"
          />
          {row.exercise.equipment === 'dumbbell' && (
            // Owner 2026-12-27: beside the how-to, the plates for the weight set now (DUMBBELL LOAD, as WEIGHT's button).
            <SbIconButton
              icon="dumbbell"
              iconSize="md"
              tone="description"
              label={words.dumbbell.show(row.exercise.name, formatKg(form.weightG))}
              aria-haspopup="dialog"
              aria-expanded={layer === 'dumbbell'}
              onClick={() => onOpenLayer('dumbbell')}
              className="-ms-sb-xs flex-none aria-expanded:bg-sb-accent-container aria-expanded:text-sb-on-accent-container"
            />
          )}
        </SbBox>
        <SbBox direction="row" align="center" gap="sm">
          <SbText variant="label" tone="accent">
            {setLabel}
          </SbText>
          <span aria-hidden="true" className="flex gap-sb-2xs">
            {Array.from({ length: row.sets }, (_, k) => {
              const fill = k < row.done ? 'bg-sb-on-surface' : k === row.done ? 'bg-sb-accent' : 'bg-sb-disabled';
              return <span key={k} className={`h-1 ${wide ? 'w-6' : 'w-5'} ${fill}`} />;
            })}
          </span>
        </SbBox>
      </SbBox>
      <div className="mt-sb-lg grid grid-cols-[minmax(0,1fr)_auto] items-center gap-x-sb-xs gap-y-sb-sm">
        {row.exercise.equipment === 'dumbbell' ? (
          <button
            type="button"
            aria-label={words.dumbbell.open(formatKg(form.weightG))}
            aria-haspopup="dialog"
            onClick={() => onOpenLayer('dumbbell')}
            className={`${DUMBBELL_BUTTON} ${wide ? 'h-11' : 'h-14'}`}
          >
            <SbText id={weightId} variant="label" tone="description">
              {words.weight}
            </SbText>
            <SbIcon name="dumbbell" size="sm" className="text-sb-description" />
          </button>
        ) : (
          <SbText id={weightId} variant="label" tone="description">
            {words.weight}
          </SbText>
        )}
        <SbStepper
          label={words.weight}
          aria-labelledby={weightId}
          size="xl"
          value={form.weightG}
          onValueChange={model.setWeight}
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
          ref={repsRef}
          label={words.reps}
          aria-labelledby={repsId}
          size="xl"
          value={form.reps}
          onValueChange={model.setReps}
          min={0}
          max={MAX_REPS}
          lessLabel={words.fewerReps}
          moreLabel={words.moreReps}
          className="w-52"
        />
      </div>
    </>
  );
  const restBlock = model.rest && (
    <RestBlock
      ref={restRef}
      restOf={model.rest.setId}
      endMs={model.rest.endMs}
      totalMs={model.rest.totalMs}
      setNumber={setNumber}
      needsTap={needsTap}
      onAddMinute={model.addRestMinute}
    />
  );
  const action = (
    <SbBox direction="column" gap="sm">
      <SbSplitButton
        label={words.logSet(setNumber)}
        onClick={model.logSet}
        menuLabel={words.moreForSet}
        coverFrom={() => restRef.current ?? repsRef.current}
        menu={
          lastSet ? (
            <button
              type="button"
              role="menuitem"
              aria-label={words.undoSetLabel(row.done, lastDetail!)}
              onClick={model.undo}
              className="sb-state-layer flex h-14 w-full items-center gap-sb-sm px-sb-md text-start"
            >
              <SbIcon name="undo" />
              <SbText variant="label" size="sm" className="grow">
                {words.undoSet(row.done)}
              </SbText>
              <SbText variant="body" tone="description" className="tabular-nums">
                {lastDetail}
              </SbText>
            </button>
          ) : (
            // Nothing to undo: still there and read out, greyed, saying why (owner 2026-12-27).
            <button
              type="button"
              role="menuitem"
              aria-disabled="true"
              aria-labelledby={`${noneId}-label`}
              aria-describedby={noneId}
              data-disabled
              className="sb-state-layer flex min-h-14 w-full items-center gap-sb-sm px-sb-md py-sb-xs text-start text-sb-disabled"
            >
              <SbIcon name="undo" />
              <SbBox direction="column" gap="2xs" grow>
                <SbText variant="label" size="sm" tone="inherit" id={`${noneId}-label`}>
                  {words.undoSetNone}
                </SbText>
                <SbText variant="body" tone="description" id={noneId}>
                  {words.nothingToUndo}
                </SbText>
              </SbBox>
            </button>
          )
        }
      />
      {tabOnly && (
        <SbText as="p" variant="body" tone="description">
          {words.notKeptOffline}
        </SbText>
      )}
    </SbBox>
  );

  if (wide) {
    return (
      <SbCard aria-labelledby={titleId} className="sticky top-[var(--sb-page-header-size,0px)] min-w-0">
        <SbBox direction="column" grow>
          {head}
          <SbBox direction="column" pt="lg" gap="lg" className="mt-auto">
            {restBlock}
            {action}
          </SbBox>
        </SbBox>
      </SbCard>
    );
  }
  return (
    <div data-layout="stacked" className="flex min-h-0 grow flex-col">
      <div className="flex min-h-0 grow flex-col [container:session-room/size]">
        <SbScroll className="grow">
          <div className={STACK}>
            {banner}
            {list}
            <section aria-labelledby={titleId} className={STACKED_FORM}>
              {head}
              {restBlock && <div className="pt-sb-lg">{restBlock}</div>}
            </section>
          </div>
        </SbScroll>
      </div>
      <div className="flex-none px-sb-md pt-sb-lg pb-sb-md">{action}</div>
    </div>
  );
}
