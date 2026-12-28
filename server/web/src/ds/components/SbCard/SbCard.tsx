import { useId, type HTMLAttributes, type ReactNode, type Ref } from 'react';
import { cx } from '../../foundation/cx';
import { SbBox } from '../SbBox';
import { SbHeading } from '../SbHeading';
import { SbSurface } from '../SbSurface';
import { SbText } from '../SbText';
import './SbCard.css';

export interface SbCardProps extends Omit<HTMLAttributes<HTMLElement>, 'title'> {
  /** The card's heading (level 2); it names the section. @default undefined */
  title?: string;
  /** A line under the title. @default undefined */
  description?: string;
  /** A free slot at the end of the header. @default undefined */
  action?: ReactNode;
  /** The 45° cut corner. @default true */
  cut?: boolean;
  /** The header stays at the top of the scroller the card is in while the body scrolls under it (a list's count,
   * search and NEW in a pane of its own). @default false */
  sticky?: boolean;
  /** `none`: no padding above and below the body, for a card that holds nothing but rows. @default undefined */
  bodyPy?: 'none';
  /** The element rendered. @default 'section' */
  as?: 'section' | 'div';
  /** The root element. @default undefined */
  ref?: Ref<HTMLElement>;
  /** The content, 16 px apart. @default undefined */
  children?: ReactNode;
}

export function SbCard({
  title,
  description,
  action,
  cut = true,
  sticky = false,
  bodyPy,
  as = 'section',
  className,
  children,
  ...rest
}: SbCardProps) {
  const titleId = useId();
  const hasHeader = Boolean(title || description || action);
  return (
    <SbBox
      aria-labelledby={title ? titleId : undefined}
      {...rest}
      as={as}
      data-component="SbCard"
      data-body-py={bodyPy}
      data-sticky={sticky || undefined}
      className={cx('flex min-w-0 flex-col', className)}
    >
      <SbSurface cut={cut} className="grow">
        {/* `data-bounds`: a popover opened in it (SbSelect's) stays inside its content box. */}
        <SbBox data-part="body" data-bounds="" gap="md" direction="column">
          {hasHeader && (
            // Clear of the cut corner.
            <SbBox data-part="header" direction="row" gap="md" align="center" justify="between" wrap pe={cut ? 'md' : undefined}>
              <SbBox direction="column" gap="2xs" className="min-w-0">
                {title && (
                  <SbHeading level={2} id={titleId}>
                    {title}
                  </SbHeading>
                )}
                {description && (
                  <SbText variant="body" tone="description">
                    {description}
                  </SbText>
                )}
              </SbBox>
              {action}
            </SbBox>
          )}
          {children}
        </SbBox>
      </SbSurface>
    </SbBox>
  );
}
