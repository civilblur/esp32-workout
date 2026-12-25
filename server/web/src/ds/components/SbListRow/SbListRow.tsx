import type { ElementType, HTMLAttributes, ReactNode, Ref } from 'react';
import { cx } from '../../foundation/cx';
import '../../foundation/stateLayer.css';
import type { SbTone } from '../../foundation/types';
import { SbBadge, type SbBadgeProps } from '../SbBadge';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import './SbListRow.css';

export interface SbListRowProps extends Omit<HTMLAttributes<HTMLElement>, 'children' | 'onClick' | 'aria-label'> {
  /** The row's main text. */
  label: string;
  /** A second line under the label. @default undefined */
  description?: string;
  /** A value at the end. @default undefined */
  value?: string;
  /** The value's colour role. @default 'description' */
  valueTone?: SbTone;
  /** A free slot before the text (a picture, an icon). @default undefined */
  start?: ReactNode;
  /** A free slot after the value. No controls in it when the row is a button or a link. @default undefined */
  end?: ReactNode;
  /** A `›` at the end: the row opens something. @default false */
  chevron?: boolean;
  /** The chosen row of its list: accent mark and fade. @default false */
  selected?: boolean;
  /** Makes the row a button (with `href`, the link's click). @default undefined */
  onClick?: () => void;
  /** Makes the row a link. @default undefined */
  href?: string;
  /** The read-out name of a button or link row, where its text does not say enough. @default undefined */
  ariaLabel?: string;
  /** A tag beside the label. @default undefined */
  badgeLabel?: SbBadgeProps['label'];
  /** The root element. @default undefined */
  ref?: Ref<HTMLElement>;
}

export function SbListRow({
  label,
  description,
  value,
  valueTone = 'description',
  start,
  end,
  chevron = false,
  selected = false,
  onClick,
  href,
  ariaLabel,
  badgeLabel,
  className,
  ...rest
}: SbListRowProps) {
  const interactive = href !== undefined || onClick !== undefined;
  const element = href !== undefined ? 'a' : onClick ? 'button' : 'div';
  const Root = element as ElementType;
  return (
    <Root
      {...rest}
      type={element === 'button' ? 'button' : undefined}
      href={href}
      onClick={onClick}
      aria-label={interactive ? ariaLabel : undefined}
      aria-current={interactive && selected ? true : undefined}
      data-component="SbListRow"
      data-interactive={interactive || undefined}
      data-selected={selected || undefined}
      className={cx(interactive && 'sb-state-layer', className)}
    >
      {start && <span data-part="start">{start}</span>}
      <span data-part="content">
        <span data-part="title">
          <SbText variant="title">{label}</SbText>
          {badgeLabel && <SbBadge label={badgeLabel} />}
        </span>
        {description && (
          <SbText variant="body" tone="description">
            {description}
          </SbText>
        )}
      </span>
      {value && (
        <SbText variant="body" tone={valueTone} data-part="value">
          {value}
        </SbText>
      )}
      {end && <span data-part="end">{end}</span>}
      {chevron && <SbIcon name="forward" size="sm" className="text-sb-description" />}
    </Root>
  );
}
