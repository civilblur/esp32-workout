import type { Ref, SVGAttributes } from 'react';
import { cx } from '../../foundation/cx';
import { iconPaths } from './paths';

export type SbIconName = keyof typeof iconPaths;
export type SbIconSize = 'sm' | 'md' | 'lg';

export interface SbIconProps extends Omit<SVGAttributes<SVGSVGElement>, 'name' | 'children'> {
  /** Which icon. */
  name: SbIconName;
  /** 16, 20 or 24 px. @default 'md' */
  size?: SbIconSize;
  /** What the icon says on its own; without it the icon is decoration and hidden. @default undefined */
  label?: string;
  /** The `svg` element. @default undefined */
  ref?: Ref<SVGSVGElement>;
}

const pixels: Record<SbIconSize, number> = { sm: 16, md: 20, lg: 24 };

export function SbIcon({ name, size = 'md', label, className, ...rest }: SbIconProps) {
  return (
    <svg
      {...rest}
      data-component="SbIcon"
      data-size={size}
      className={cx('shrink-0', className)}
      width={pixels[size]}
      height={pixels[size]}
      viewBox="0 0 24 24"
      fill="none"
      stroke="currentColor"
      strokeWidth={1.5}
      focusable="false"
      {...(label ? { role: 'img', 'aria-label': label } : { 'aria-hidden': true })}
    >
      <path d={iconPaths[name]} />
    </svg>
  );
}
