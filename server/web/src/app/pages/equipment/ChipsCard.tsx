/** The weight chips: each weight with how many are owned. A new chip's weight is typed. */
import { SbBox, SbButton, SbCard, SbField, SbStepper, useSbWidth } from '../../../ds';
import { formatKg, parseKg } from '../../../model/kg';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { addChip, CHIP_COUNT, removeRow, updateChip, type ChipRow, type EquipmentDraft } from './equipmentDraft';
import { Caption, Header, Remove, Weight } from './parts';

const words = copy.equipment;

interface CardProps {
  draft: EquipmentDraft;
  errors: Record<string, string>;
  onChange: (draft: EquipmentDraft) => void;
}

export function ChipsCard({ draft, errors, onChange }: CardProps) {
  const phone = useSbWidth() === 'phone';
  const columns = phone
    ? 'grid-cols-[minmax(0,1fr)_138px_44px] gap-sb-sm'
    : 'grid-cols-[96px_136px_44px] justify-between gap-sb-xs';
  return (
    <SbCard title={words.chips} className="min-w-0 grow basis-[21.5rem]">
      <SbBox direction="column">
        <Header columns={columns}>
          <Caption text={words.weight} end={!phone} />
          <Caption text={words.owned} />
        </Header>
        <SbBox as="ul" aria-label={words.chips}>
          {draft.chips
            .filter((row) => !row.removed)
            .map((row) => (
              <Chip
                key={row.id}
                row={row}
                columns={columns}
                phone={phone}
                error={errors[row.id]}
                onChange={(change) => onChange(updateChip(draft, row.id, change))}
                onRemove={() => onChange(removeRow(draft, row.id))}
              />
            ))}
        </SbBox>
      </SbBox>
      <SbBox className="mt-auto">
        <SbButton label={words.addChip} iconStart="plus" onClick={() => onChange(addChip(draft))} />
      </SbBox>
    </SbCard>
  );
}

interface ChipProps {
  row: ChipRow;
  columns: string;
  phone: boolean;
  error: string | undefined;
  onChange: (change: Partial<ChipRow>) => void;
  onRemove: () => void;
}

function Chip({ row, columns, phone, error, onChange, onRemove }: ChipProps) {
  const grams = parseKg(row.weightText);
  const name = grams === null ? words.newChip : words.kgValue(formatKg(grams));
  return (
    <SbBox as="li" direction="column" className="min-h-[64px] justify-center border-b border-sb-outline">
      <SbBox className={`grid items-center ${columns}`}>
        <SbBox className={phone ? 'min-w-0' : 'text-end'}>
          {row.isNew ? (
            <SbField label={words.newChipWeight} labelHidden>
              <SbField.Input
                inputMode="decimal"
                autoFocus
                aria-invalid={error ? true : undefined}
                value={row.weightText}
                onValueChange={(weightText) => onChange({ weightText })}
              />
            </SbField>
          ) : (
            <Weight text={row.weightText} />
          )}
        </SbBox>
        <SbStepper
          label={words.chipsOwned(name)}
          value={row.count}
          onValueChange={(count) => onChange({ count })}
          {...CHIP_COUNT}
          lessLabel={words.fewerChips(name)}
          moreLabel={words.moreChips(name)}
        />
        <Remove label={words.removeChip(name)} onClick={onRemove} />
      </SbBox>
      {error && <Warning>{error}</Warning>}
    </SbBox>
  );
}
