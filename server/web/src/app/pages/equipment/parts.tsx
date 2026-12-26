/** What the plates' and the handles' rows share (`WebEquipment.dc.html`). */
import type { ReactNode } from 'react';

import { SbBox, SbIconButton, SbText } from '../../../ds';
import { copy } from '../../copy';

/** A stored weight, its unit small and dim. */
export function Weight({ text }: { text: string }) {
  const unit = ` ${copy.equipment.kg}`;
  return (
    <SbText variant="title" className="whitespace-nowrap tabular-nums">
      {text}
      <SbText variant="body" tone="description">
        {unit}
      </SbText>
    </SbText>
  );
}

export function Remove({ label, onClick }: { label: string; onClick: () => void }) {
  return <SbIconButton icon="close" tone="description" label={label} onClick={onClick} />;
}

/** A column's caption. */
export function Caption({ text, end = false }: { text: string; end?: boolean }) {
  return (
    <SbText variant="label" tone="description" className={end ? 'text-end' : undefined}>
      {text}
    </SbText>
  );
}

/** The captions over a table's columns; each control says its own name. */
export function Header({ columns, children }: { columns: string; children: ReactNode }) {
  return (
    <SbBox aria-hidden className={`grid border-b border-sb-outline pb-sb-xs ${columns}`}>
      {children}
    </SbBox>
  );
}
