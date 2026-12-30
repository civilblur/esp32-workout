/** LOAD A DUMBBELL: how the draft's handles and plates make a weight, for two dumbbells (W27). */
import { useState, type ReactNode } from 'react';

import { SbBox, SbCard, SbField, SbIcon, SbSelect, SbStepper, SbText, useSbWidth } from '../../../ds';
import { planDumbbell } from '../../../model/dumbbell';
import { formatKg, parseKg } from '../../../model/kg';
import { copy } from '../../copy';
import { DumbbellDrawing } from '../../graphics/DumbbellDrawing';
import { loadLine, STEP_G, type EquipmentDraft, type HandleRow } from './equipmentDraft';

const words = copy.equipment;

const DUMBBELLS = 2;
const START_G = 8000;
const MAX_G = 100_000;

const gramsOf = (row: { weightText: string }) => parseKg(row.weightText) ?? 0;
const optionOf = (row: HandleRow) => ({
  value: row.id,
  label: words.handleOption(row.name.trim() || words.newHandle, formatKg(gramsOf(row))),
});

export function LoadCard({ draft }: { draft: EquipmentDraft }) {
  const wide = useSbWidth() === 'wide';
  const [weightG, setWeightG] = useState(START_G);
  const [picked, setPicked] = useState<string | null>(null);
  const handles = draft.handles.filter((row) => !row.removed);
  const handle = handles.find((row) => row.id === picked) ?? handles.find((row) => row.isDefault) ?? handles[0];
  // A plate of which none are owned is hidden on SAVE, so it is not loaded now either.
  const plates = draft.plates
    .filter((row) => !row.removed && row.count > 0)
    .map((row) => ({ weightG: gramsOf(row), count: row.count }));
  // Planned as if the handles were there: too few of them is said beside what is short (E10).
  const plan =
    handle &&
    planDumbbell(weightG, { weightG: gramsOf(handle), count: Math.max(handle.count, DUMBBELLS) }, plates, DUMBBELLS);
  const line = handle && plan ? loadLine(plan, DUMBBELLS, handle.count) : null;
  // After the next load's weight, on the same line.
  const nextDetail = line?.nextDetail && ` ${line.nextDetail}`;

  return (
    <SbCard title={words.load}>
      <SbBox direction="column" gap="lg">
        <SbBox direction="row" gap="xl" align="center" wrap>
          <SbBox direction="column" gap="md" className="min-w-0 grow basis-[16rem]">
            <SbBox direction="column" gap="2xs">
              <SbText variant="label" tone="description">
                {words.weightKg}
              </SbText>
              <SbStepper
                label={words.weightKg}
                value={weightG}
                onValueChange={setWeightG}
                min={0}
                max={MAX_G}
                step={STEP_G}
                format={formatKg}
                parse={parseKg}
                unit={words.kg}
                size="xl"
                lessLabel={words.lighter}
                moreLabel={words.heavier}
              />
            </SbBox>
            {handle && (
              <SbField label={words.handle}>
                <SbSelect value={handle.id} options={handles.map(optionOf)} onValueChange={setPicked} />
              </SbField>
            )}
          </SbBox>
          {plan && (
            <SbBox className={`min-w-0 grow-[2.4] basis-[22rem] ${wide ? 'border-l border-sb-outline ps-sb-lg' : ''}`}>
              <DumbbellDrawing handleG={plan.handleG} sidePlatesG={plan.ideal.sidePlatesG} />
            </SbBox>
          )}
        </SbBox>
        <SbBox direction="column" gap="md" pt="md" className="border-t border-sb-outline">
          {!line ? (
            <SbText variant="body" tone="description">
              {words.noHandle}
            </SbText>
          ) : (
            <>
              <SbText variant="title" tone="accent" className="tabular-nums">
                {line.loaded}
              </SbText>
              <SbBox direction={wide ? 'row' : 'column'} gap={wide ? 'xl' : 'md'} wrap={wide}>
                {line.next && (
                  <Result label={line.nextIsLighter ? words.nextLighter : words.nextHeavier}>
                    <SbText variant="body">{line.next}</SbText>
                    <SbText variant="body" tone="description">
                      {nextDetail}
                    </SbText>
                  </Result>
                )}
                <Result label={words.forDumbbells(DUMBBELLS)}>
                  <SbText variant="body">{line.needs}</SbText>
                </Result>
                <Result label={words.youOwn}>
                  <SbBox
                    direction="row"
                    gap="xs"
                    align="center"
                    className={line.enough ? undefined : 'text-sb-warning'}
                  >
                    <SbIcon name={line.enough ? 'check' : 'warning'} size="sm" />
                    <SbText variant="body" tone="inherit">
                      {line.short ?? words.enough}
                    </SbText>
                  </SbBox>
                </Result>
              </SbBox>
            </>
          )}
        </SbBox>
      </SbBox>
    </SbCard>
  );
}

function Result({ label, children }: { label: string; children: ReactNode }) {
  return (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbText as="div" variant="body" className="tabular-nums">
        {children}
      </SbText>
    </SbBox>
  );
}
