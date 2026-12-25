import type { ElementType, HTMLAttributes, ReactNode, Ref } from 'react';
import { cx } from '../../foundation/cx';
import type { SbTone } from '../../foundation/types';
import { resolveText, type SbTextType } from './resolveText';

export type SbTextElement = 'span' | 'p' | 'div' | 'label' | 'strong' | 'time';

interface SbTextBaseProps extends HTMLAttributes<HTMLElement> {
  /** The element rendered. @default 'span' */
  as?: SbTextElement;
  /** The colour role. @default 'default' */
  tone?: SbTone;
  /** One line, cut with an ellipsis. @default false */
  truncate?: boolean;
  /** With `as="label"`: the control it names. @default undefined */
  htmlFor?: string;
  /** With `as="time"`: the machine-readable time. @default undefined */
  dateTime?: string;
  /** The root element. @default undefined */
  ref?: Ref<HTMLElement>;
  /** The text. */
  children: ReactNode;
}

export type SbTextProps = SbTextBaseProps & SbTextType;

export function SbText({ as = 'span', variant, size, tone = 'default', truncate, className, ...rest }: SbTextProps) {
  const Root = as as ElementType;
  const text = resolveText(variant, size, tone);
  return (
    <Root
      {...rest}
      data-component="SbText"
      data-variant={variant}
      data-size={text.size}
      data-truncate={truncate || undefined}
      className={cx(text.className, truncate && 'block min-w-0 truncate', className)}
    />
  );
}
