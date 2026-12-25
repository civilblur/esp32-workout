/**
 * The handles: a table, on a phone stacked rows. A stored handle's name and weight are text, as the mockup draws them;
 * pressing one turns the row's two into fields.
 */
import { useState, type ReactNode } from 'react';

import { SbBox, SbButton, SbCard, SbField, SbRadio, SbStepper, SbText, useSbWidth } from '../../../ds';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import {
  addHandle,
  HANDLE_COUNT,
  removeRow,
  setDefaultHandle,
  updateHandle,
  type EquipmentDraft,
  type HandleRow,
} from './equipmentDraft';
import { Caption, Header, Remove, Weight } from './parts';

const words = copy.equipment;

const COLUMNS = 'grid-cols-[minmax(7rem,1fr)_80px_136px_72px_44px] gap-sb-xs';

interface CardProps {
  draft: EquipmentDraft;
  errors: Record<string, string>;
  onChange: (draft: EquipmentDraft) => void;
}

export function HandlesCard({ draft, errors, onChange }: CardProps) {
  const phone = useSbWidth() === 'phone';
  return (
    <SbCard title={words.handles} className="min-w-0 grow-[1.8] basis-[33rem]">
      <SbBox direction="column">
        {!phone && (
          <Header columns={COLUMNS}>
            <Caption text={words.name} />
            <Caption text={words.weight} end />
            <Caption text={words.owned} />
            <Caption text={words.default} />
          </Header>
        )}
        <SbBox as="ul" aria-label={words.handles}>
          {draft.handles
            .filter((row) => !row.removed)
            .map((row) => (
              <Handle
                // Mounted anew once saved, so the text comes back.
                key={`${row.id}:${row.source?.changeNo ?? 0}`}
                row={row}
                phone={phone}
                error={errors[row.id]}
                onChange={(change) => onChange(updateHandle(draft, row.id, change))}
                onDefault={() => onChange(setDefaultHandle(draft, row.id))}
                onRemove={() => onChange(removeRow(draft, row.id))}
              />
            ))}
        </SbBox>
      </SbBox>
      <SbBox className="mt-auto">
        <SbButton label={words.addHandle} iconStart="plus" onClick={() => onChange(addHandle(draft))} />
      </SbBox>
    </SbCard>
  );
}

interface HandleProps {
  row: HandleRow;
  phone: boolean;
  error: string | undefined;
  onChange: (change: Partial<HandleRow>) => void;
  onDefault: () => void;
  onRemove: () => void;
}

function Handle({ row, phone, error, onChange, onDefault, onRemove }: HandleProps) {
  // The pressed text, whose field takes the focus.
  const [pressed, setPressed] = useState<'name' | 'weight' | null>(null);
  const fields = row.isNew || pressed !== null || error !== undefined;
  const subject = row.name.trim() || words.newHandle;
  const invalid = (message: string) => (error === message ? true : undefined);

  const name = fields ? (
    <SbField label={words.handleName} labelHidden>
      <SbField.Input
        autoFocus={pressed === 'name' || row.isNew}
        aria-invalid={invalid(words.nameError)}
        value={row.name}
        onValueChange={(value) => onChange({ name: value })}
      />
    </SbField>
  ) : (
    <Press label={words.editName(row.name)} onClick={() => setPressed('name')}>
      <SbText variant="title">{row.name}</SbText>
    </Press>
  );
  const weight = fields ? (
    <SbField label={words.handleWeight} labelHidden>
      <SbField.Input
        inputMode="decimal"
        autoFocus={pressed === 'weight'}
        aria-invalid={invalid(words.weightError)}
        value={row.weightText}
        onValueChange={(weightText) => onChange({ weightText })}
      />
    </SbField>
  ) : (
    <Press label={words.editWeight(row.name, row.weightText)} end={!phone} onClick={() => setPressed('weight')}>
      <Weight text={row.weightText} />
    </Press>
  );
  const owned = (
    <SbStepper
      label={words.handlesOwned(subject)}
      value={row.count}
      onValueChange={(count) => onChange({ count })}
      {...HANDLE_COUNT}
      lessLabel={words.fewerHandles(subject)}
      moreLabel={words.moreHandles(subject)}
    />
  );
  const radio = (
    <SbRadio
      name="default-handle"
      value={row.id}
      checked={row.isDefault}
      onCheckedChange={onDefault}
      label={row.isDefault ? words.isDefault(subject) : words.makeDefault(subject)}
    />
  );
  const remove = <Remove label={words.removeHandle(subject)} onClick={onRemove} />;

  return (
    <SbBox
      as="li"
      direction="column"
      gap={phone ? '2xs' : undefined}
      py={phone ? 'sm' : undefined}
      className={`border-sb-outline ${phone ? 'border-t last:border-b' : 'min-h-[64px] justify-center border-b'}`}
    >
      {phone ? (
        <>
          <SbBox direction="row" gap="sm" align="center" justify="between">
            <SbBox className="min-w-0 grow">{name}</SbBox>
            {remove}
          </SbBox>
          <SbBox className="grid grid-cols-[minmax(0,1fr)_138px_72px] items-end gap-sb-sm">
            <Labelled text={words.weight}>{weight}</Labelled>
            <Labelled text={words.owned}>{owned}</Labelled>
            <Labelled text={words.default}>{radio}</Labelled>
          </SbBox>
        </>
      ) : (
        <SbBox className={`grid items-center ${COLUMNS}`}>
          <SbBox className="min-w-0">{name}</SbBox>
          <SbBox className="text-end">{weight}</SbBox>
          {owned}
          <SbBox>{radio}</SbBox>
          {remove}
        </SbBox>
      )}
      {error && <Warning>{error}</Warning>}
    </SbBox>
  );
}

/** A text that is pressed to change it: it looks like the mockup's plain text. */
function Press({
  label,
  end = false,
  onClick,
  children,
}: {
  label: string;
  end?: boolean;
  onClick: () => void;
  children: ReactNode;
}) {
  return (
    <button
      type="button"
      aria-label={label}
      onClick={onClick}
      className={`sb-state-layer min-h-[44px] w-full ${end ? 'text-end' : 'text-start'}`}
    >
      {children}
    </button>
  );
}

function Labelled({ text, children }: { text: string; children: ReactNode }) {
  return (
    <SbBox direction="column" gap="2xs" align="stretch">
      <Caption text={text} />
      <SbBox direction="row" align="center" className="min-h-[46px]">
        <SbBox className="grow">{children}</SbBox>
      </SbBox>
    </SbBox>
  );
}
