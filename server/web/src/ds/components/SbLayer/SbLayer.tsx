import { useId, type DialogHTMLAttributes, type ReactNode } from 'react';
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
  /** The header's text; it names the dialog. */
  title: string;
  /** ×, Escape or the browser's back gesture asks to close. */
  onClose: () => void;
  /** Fixed under the scrolling body (actions). @default undefined */
  footer?: ReactNode;
  /** The body; it scrolls. @default undefined */
  children?: ReactNode;
}

export function SbLayer({ open, ...rest }: SbLayerProps) {
  return open ? <SbLayerDialog {...rest} /> : null;
}

function SbLayerDialog({ title, onClose, footer, children, className, ...rest }: Omit<SbLayerProps, 'open'>) {
  const dialog = useModalDialog(onClose);
  const messages = useSbMessages();
  const phone = useSbWidth() === 'phone';
  const titleId = useId();
  const side = phone ? 'md' : 'lg';
  return (
    <dialog
      {...rest}
      {...dialog}
      aria-labelledby={titleId}
      data-component="SbLayer"
      data-phone={phone || undefined}
      className={cx('sb-modal', className)}
    >
      <SbSurface cut={!phone} outline={!phone}>
        <SbBox as="header" data-part="header" direction="row" gap="sm" align="center" justify="between" ps={side}>
          <SbHeading level={2} variant="title" id={titleId} className="min-w-0">
            {title}
          </SbHeading>
          <SbIconButton icon="close" iconSize="md" label={messages.layer.close} onClick={onClose} />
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
