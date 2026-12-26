/**
 * DUMBBELL LOAD (`WebSession.dc.html` state `dumbbell`, GLOSSARY "Dumbbell view"): how to load one dumbbell for the
 * form's weight, as the board's `dumbbell_view_copy.cpp` and the Equipment page's LOAD A DUMBBELL; USE takes the other
 * load the owned plates make.
 */
import { SbBox, SbButton, SbIcon, SbLayer, SbText } from '../../../ds';
import { planDumbbell } from '../../../model/dumbbell';
import { formatKg } from '../../../model/kg';
import type { Exercise } from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { DumbbellDrawing } from '../../graphics/DumbbellDrawing';
import { loadLine } from '../equipment/equipmentDraft';

const words = copy.session.dumbbell;

/** The board's default for a dumbbell exercise that says no number. */
const DEFAULT_DUMBBELLS = 2;

const sideKg = (handleG: number, loadedG: number) => formatKg((loadedG - handleG) / 2);
const platesText = (plates: number[]) => plates.map(formatKg).join(' + ');

export interface DumbbellLayerProps {
  exercise: Exercise;
  weightG: number;
  open: boolean;
  onClose: () => void;
  /** USE: the other load is the form's weight now. */
  onUse: (weightG: number) => void;
}

export function DumbbellLayer({ open, onClose, ...rest }: DumbbellLayerProps) {
  return (
    <SbLayer open={open} title={words.title} onClose={onClose}>
      <Load {...rest} onClose={onClose} />
    </SbLayer>
  );
}

function Load({ exercise, weightG, onClose, onUse }: Omit<DumbbellLayerProps, 'open'>) {
  const snapshot = useSnapshot();
  const handles = snapshot.handles.filter((h) => !h.hidden);
  // The exercise's handle, else the default one, else any (the board's `find_handle`).
  const handle = handles.find((h) => h.id === exercise.handleId) ?? handles.find((h) => h.isDefault) ?? handles[0];
  const dumbbells = exercise.dumbbells ?? DEFAULT_DUMBBELLS;
  // Planned as if the handles were there: too few of them is said with what is short (E10).
  const enough = handle && { ...handle, count: Math.max(handle.count, dumbbells) };
  const plan = enough && planDumbbell(weightG, enough, snapshot.plates, dumbbells);
  if (!handle || !plan) {
    return (
      <SbText variant="body" tone="description">
        {copy.equipment.noHandle}
      </SbText>
    );
  }
  const { handleG, ideal, other, shortages } = plan;
  const short = loadLine(plan, dumbbells, handle.count).short;
  const eachSide = sideKg(handleG, ideal.loadedG);
  const otherLabel = shortages.length > 0 ? words.nearest : plan.isOtherLighter ? words.lighter : words.heavier;
  return (
    <>
      <SbBox direction="row" gap="md" align="end">
        <Figure label={words.entered} weightG={weightG} />
        <SbIcon name="forward" size="lg" className="mb-sb-sm text-sb-description" />
        <Figure label={words.loaded} weightG={ideal.loadedG} accent />
      </SbBox>
      <SbText variant="label" tone="description" className="tabular-nums">
        {ideal.sidePlatesG.length === 0
          ? words.eachSideBare(eachSide)
          : words.eachSide(eachSide, platesText(ideal.sidePlatesG))}
      </SbText>
      <DumbbellDrawing handleG={handleG} sidePlatesG={ideal.sidePlatesG} />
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
