/** The weight plates: each weight with how many are owned. A new plate's weight is typed. */
import { SbBox, SbButton, SbCard, SbField, SbStepper, useSbWidth } from '../../../ds';
import { formatKg, parseKg } from '../../../model/kg';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { addPlate, PLATE_COUNT, removeRow, updatePlate, type PlateRow, type EquipmentDraft } from './equipmentDraft';
import { Caption, Header, Remove, Weight } from './parts';

const words = copy.equipment;

interface CardProps {
  draft: EquipmentDraft;
  errors: Record<string, string>;
  onChange: (draft: EquipmentDraft) => void;
}

export function PlatesCard({ draft, errors, onChange }: CardProps) {
  const phone = useSbWidth() === 'phone';
  const columns = phone
    ? 'grid-cols-[minmax(0,1fr)_138px_44px] gap-sb-sm'
    : 'grid-cols-[96px_136px_44px] justify-between gap-sb-xs';
  return (
    <SbCard title={words.plates} className="min-w-0 grow basis-[21.5rem]">
      <SbBox direction="column">
        <Header columns={columns}>
          <Caption text={words.weight} end={!phone} />
          <Caption text={words.owned} />
        </Header>
        <SbBox as="ul" aria-label={words.plates}>
          {draft.plates
            .filter((row) => !row.removed)
            .map((row) => (
              <Plate
                key={row.id}
                row={row}
                columns={columns}
                phone={phone}
                error={errors[row.id]}
                onChange={(change) => onChange(updatePlate(draft, row.id, change))}
                onRemove={() => onChange(removeRow(draft, row.id))}
              />
            ))}
        </SbBox>
      </SbBox>
      <SbBox className="mt-auto">
        <SbButton label={words.addPlate} iconStart="plus" onClick={() => onChange(addPlate(draft))} />
      </SbBox>
    </SbCard>
  );
}

interface PlateProps {
  row: PlateRow;
  columns: string;
  phone: boolean;
  error: string | undefined;
  onChange: (change: Partial<PlateRow>) => void;
  onRemove: () => void;
}

function Plate({ row, columns, phone, error, onChange, onRemove }: PlateProps) {
  const grams = parseKg(row.weightText);
  const name = grams === null ? words.newPlate : words.kgValue(formatKg(grams));
  return (
    <SbBox as="li" direction="column" className="min-h-[64px] justify-center border-b border-sb-outline">
      <SbBox className={`grid items-center ${columns}`}>
        <SbBox className={phone ? 'min-w-0' : 'text-end'}>
          {row.isNew ? (
            <SbField label={words.newPlateWeight} labelHidden>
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
          label={words.platesOwned(name)}
          value={row.count}
          onValueChange={(count) => onChange({ count })}
          {...PLATE_COUNT}
          lessLabel={words.fewerPlates(name)}
          moreLabel={words.morePlates(name)}
        />
        <Remove label={words.removePlate(name)} onClick={onRemove} />
      </SbBox>
      {error && <Warning>{error}</Warning>}
    </SbBox>
  );
}
