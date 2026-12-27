import { useId, useRef, type DialogHTMLAttributes, type ReactNode } from 'react';
import { cx } from '../../foundation/cx';
import { useSbMessages } from '../../foundation/SbProvider';
import { useModalDialog } from '../../foundation/useModalDialog';
import { useSbWidth } from '../../foundation/width';
import { SbBox } from '../SbBox';
import { SbDivider } from '../SbDivider';
import { SbHeading } from '../SbHeading';
import { SbIconButton } from '../SbIconButton';
import { SbScroll } from '../SbScroll';
import { SbSurface } from '../SbSurface';
import './SbLayer.css';

export interface SbLayerProps extends Omit<
  DialogHTMLAttributes<HTMLDialogElement>,
  'children' | 'open' | 'title' | 'onClose' | 'onCancel' | 'onKeyDown'
> {
  /** Shown, over everything. */
  open: boolean;
  /** The header's text; it names the dialog, unless `aria-label` does. */
  title: string;
  /** ×, Escape or the browser's back gesture asks to close. */
  onClose: () => void;
  /** The read-out name of ×. @default "Close" */
  closeLabel?: string;
  /** Fixed under the scrolling body (actions). @default undefined */
  footer?: ReactNode;
  /**
   * A panel at the window's edge, full height, instead of the centred box (on a phone it is the whole screen all the
   * same): `end` for a list's editor panel over the list, `start` for the menu rail's menu. A press on the scrim
   * beside it asks to close, as × does (a centred layer keeps × as its only way out). @default undefined
   */
  side?: 'start' | 'end';
  /** The body; it scrolls. @default undefined */
  children?: ReactNode;
}

export function SbLayer({ open, ...rest }: SbLayerProps) {
  return open ? <SbLayerDialog {...rest} /> : null;
}

function SbLayerDialog({ title, onClose, closeLabel, footer, side: edge, children, className, ...rest }: Omit<SbLayerProps, 'open'>) {
  const dialog = useModalDialog(onClose);
  const messages = useSbMessages();
  const phone = useSbWidth() === 'phone';
  const titleId = useId();
  // Where the last press began: only a press begun on the scrim closes (not a selection dragged out onto it).
  const pressedScrim = useRef(false);
  const side = phone ? 'md' : 'lg';
  return (
    <dialog
      {...rest}
      {...dialog}
      aria-labelledby={rest['aria-label'] ? undefined : titleId}
      data-component="SbLayer"
      data-phone={phone || undefined}
      data-side={(!phone && edge) || undefined}
      // The scrim is the dialog itself: a press begun and ended there, not on the panel, asks to close.
      onPointerDown={(event) => {
        pressedScrim.current = event.target === event.currentTarget;
      }}
      onClick={
        edge && !phone
          ? (event) => {
              const scrim = pressedScrim.current && event.target === event.currentTarget;
              pressedScrim.current = false;
              if (scrim) onClose();
            }
          : undefined
      }
      className={cx('sb-modal', className)}
    >
      <SbSurface cut={!phone && !edge} outline={!phone && !edge}>
        <SbBox as="header" data-part="header" direction="row" gap="sm" align="center" justify="between" ps={side}>
          <SbHeading level={2} variant="title" id={titleId} className="line-clamp-2 min-w-0 wrap-anywhere">
            {title}
          </SbHeading>
          <SbIconButton icon="close" iconSize="md" label={closeLabel ?? messages.layer.close} onClick={onClose} />
        </SbBox>
        <SbDivider />
        <SbScroll className="grow">
          <SbBox direction="column" gap="md" px={side} py={side}>
            {children}
          </SbBox>
        </SbScroll>
        {footer && (
          <SbBox as="footer" px={side} py="md">
            {footer}
          </SbBox>
        )}
      </SbSurface>
    </dialog>
  );
}
