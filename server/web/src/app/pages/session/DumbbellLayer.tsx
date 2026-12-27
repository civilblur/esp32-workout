/**
 * DUMBBELL LOAD (`WebSession.dc.html` state `dumbbell`, GLOSSARY "Dumbbell view"): how to load one dumbbell for the
 * form's weight, as the board's `dumbbell_view_copy.cpp` and the Equipment page's LOAD A DUMBBELL; USE takes the other
 * load the owned plates make. ENTERED is a stepper, as on the board: − and + go to the next load the owned plates make
 * and make it the form's weight, and the plates slide on and off (mockup `docs/mockups/dumbbell-motion.html`).
 */
import { useId, useMemo } from 'react';

import { SbBox, SbButton, SbIcon, SbLayer, SbStepper, SbText } from '../../../ds';
import { findNextLoad, planDumbbell } from '../../../model/dumbbell';
import { formatKg } from '../../../model/kg';
import type { Exercise } from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { MAX_WEIGHT_G } from '../../../model/session';
import { copy } from '../../copy';
import { DumbbellDrawing } from '../../graphics/DumbbellDrawing';
import { loadLine, platesText } from '../equipment/equipmentDraft';

const words = copy.session.dumbbell;

/** The board's default for a dumbbell exercise that says no number. */
const DEFAULT_DUMBBELLS = 2;

const sideKg = (handleG: number, loadedG: number) => formatKg((loadedG - handleG) / 2);

export interface DumbbellLayerProps {
  exercise: Exercise;
  weightG: number;
  open: boolean;
  onClose: () => void;
  /** USE: the other load is the form's weight now. */
  onUse: (weightG: number) => void;
  /** ENTERED's − or +: the next load is the form's weight now, and the layer stays. */
  onStep: (weightG: number) => void;
}

export function DumbbellLayer({ open, onClose, ...rest }: DumbbellLayerProps) {
  return (
    <SbLayer open={open} title={words.title} aria-label={words.label} closeLabel={words.close} onClose={onClose}>
      <Load {...rest} onClose={onClose} />
    </SbLayer>
  );
}

function Load({ exercise, weightG, onClose, onUse, onStep }: Omit<DumbbellLayerProps, 'open'>) {
  const snapshot = useSnapshot();
  const enteredId = useId();
  const handles = snapshot.handles.filter((h) => !h.hidden);
  // The exercise's handle, else the default one, else any (the board's `find_handle`).
  const handle = handles.find((h) => h.id === exercise.handleId) ?? handles.find((h) => h.isDefault) ?? handles[0];
  const dumbbells = exercise.dumbbells ?? DEFAULT_DUMBBELLS;
  const { plates } = snapshot;
  // Planned once per weight, handle, plates and dumbbells (the sums are bounded, but not free), as if the handles were
  // there: too few of them is said with what is short (E10). Then the loads the owned plates make next to ENTERED
  // (the board's `find_next_load`), with the handles counted the same way.
  const loads = useMemo(() => {
    if (!handle) return null;
    const planned = { weightG: handle.weightG, count: Math.max(handle.count, dumbbells) };
    const plan = planDumbbell(weightG, planned, plates, dumbbells);
    if (!plan) return null;
    const nextLoad = (fromG: number, direction: -1 | 1) =>
      findNextLoad(fromG, direction, planned, plates, dumbbells, MAX_WEIGHT_G);
    return { plan, nextLoad, lighter: nextLoad(weightG, -1), heavier: nextLoad(weightG, 1) };
  }, [handle, weightG, plates, dumbbells]);
  if (!handle || !loads) {
    return (
      <SbText variant="body" tone="description">
        {copy.equipment.noHandle}
      </SbText>
    );
  }
  const { plan, nextLoad, lighter, heavier } = loads;
  const { handleG, ideal, other, shortages } = plan;
  const short = loadLine(plan, dumbbells, handle.count).short;
  const eachSide = sideKg(handleG, ideal.loadedG);
  const otherLabel = shortages.length > 0 ? words.nearest : plan.isOtherLighter ? words.lighter : words.heavier;
  return (
    <>
      {/* ENTERED over LOADED: the layer is too narrow for the stepper and the figure side by side. */}
      <SbBox direction="column" gap="2xs">
        <SbText id={enteredId} variant="label" tone="description">
          {words.entered}
        </SbText>
        <SbStepper
          label={words.entered}
          aria-labelledby={enteredId}
          size="xl"
          value={weightG}
          onValueChange={onStep}
          min={0}
          max={MAX_WEIGHT_G}
          stepTo={(fromG, direction) =>
            fromG === weightG ? (direction < 0 ? lighter : heavier) : nextLoad(fromG, direction)
          }
          format={formatKg}
          unit={words.unit}
          lessLabel={copy.session.lowerWeight}
          moreLabel={copy.session.raiseWeight}
          className="w-52"
        />
      </SbBox>
      <Figure label={words.loaded} weightG={ideal.loadedG} accent />
      <SbText variant="label" tone="description" className="tabular-nums">
        {ideal.sidePlatesG.length === 0
          ? words.eachSideBare(eachSide)
          : words.eachSide(eachSide, platesText(ideal.sidePlatesG))}
      </SbText>
      <DumbbellDrawing handleG={handleG} sidePlatesG={ideal.sidePlatesG} cropped />
      <SbBox direction="row" gap="md" justify="between">
        <SbBox direction="column" gap="2xs" className="min-w-0">
          <SbText variant="label" tone="description">
            {words.handle}
          </SbText>
          <SbText variant="body" className="wrap-anywhere">
            {copy.equipment.handleOption(handle.name, formatKg(handleG))}
          </SbText>
        </SbBox>
        <SbBox direction="column" gap="2xs" align="end">
          <SbText variant="label" tone="description">
            {words.dumbbells}
          </SbText>
          <SbText variant="body" className="tabular-nums">
            {dumbbells}
          </SbText>
        </SbBox>
      </SbBox>
      {short && (
        <SbBox direction="row" gap="xs" align="center" className="text-sb-warning">
          <SbIcon name="warning" size="sm" />
          <SbText variant="body" tone="inherit">
            {short}
          </SbText>
        </SbBox>
      )}
      {other && (
        <SbBox
          direction="row"
          gap="sm"
          align="center"
          justify="between"
          wrap
          pt="md"
          className="border-t border-sb-outline"
        >
          <SbBox direction="column" gap="2xs" className="min-w-0">
            <SbText variant="label" tone="description">
              {otherLabel}
            </SbText>
            <SbText variant="body" className="tabular-nums">
              {other.sidePlatesG.length === 0
                ? words.otherBare(formatKg(other.loadedG))
                : words.other(formatKg(other.loadedG), platesText(other.sidePlatesG))}
            </SbText>
          </SbBox>
          <SbButton
            label={words.use(formatKg(other.loadedG))}
            size="lg"
            onClick={() => {
              onUse(other.loadedG);
              onClose();
            }}
          />
        </SbBox>
      )}
    </>
  );
}

function Figure({ label, weightG, accent }: { label: string; weightG: number; accent?: boolean }) {
  return (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbBox direction="row" gap="2xs" align="baseline" className="tabular-nums">
        <SbText variant="display" size="2xl" tone={accent ? 'accent' : 'default'}>
          {formatKg(weightG)}
        </SbText>
        <SbText variant="body" tone="description">
          {words.unit}
        </SbText>
      </SbBox>
    </SbBox>
  );
}
