import { useId, type DialogHTMLAttributes } from 'react';
import { cx } from '../../foundation/cx';
import { useSbMessages } from '../../foundation/SbProvider';
import { useModalDialog } from '../../foundation/useModalDialog';
import { SbBox } from '../SbBox';
import { SbButton } from '../SbButton';
import { SbHeading } from '../SbHeading';
import { SbSurface } from '../SbSurface';
import { SbText } from '../SbText';
import './SbConfirm.css';

export interface SbConfirmProps extends Omit<
  DialogHTMLAttributes<HTMLDialogElement>,
  'children' | 'open' | 'title' | 'onClose' | 'onCancel' | 'onKeyDown'
> {
  /** Shown, over everything. */
  open: boolean;
  /** The question; it names the dialog. */
  title: string;
  /** What the action does. @default undefined */
  description?: string;
  /** The action's name ("DELETE", not "OK"). */
  confirmLabel: string;
  /** The action was chosen; the owner closes the box. */
  onConfirm: () => void;
  /** CANCEL, Escape or the browser's back gesture. */
  onCancel: () => void;
  /** The action is running: its button ignores clicks. @default false */
  busy?: boolean;
}

export function SbConfirm({ open, ...rest }: SbConfirmProps) {
  return open ? <SbConfirmDialog {...rest} /> : null;
}

function SbConfirmDialog({
  title,
  description,
  confirmLabel,
  onConfirm,
  onCancel,
  busy,
  className,
  ...rest
}: Omit<SbConfirmProps, 'open'>) {
  const dialog = useModalDialog(onCancel);
  const messages = useSbMessages();
  const id = useId();
  const descriptionId = description ? `${id}-description` : undefined;
  return (
    <dialog
      {...rest}
      {...dialog}
      role="alertdialog"
      aria-labelledby={`${id}-title`}
      aria-describedby={descriptionId}
      data-component="SbConfirm"
      className={cx('sb-modal', className)}
    >
      <SbSurface cut>
        <SbBox direction="column" gap="md" p="lg">
          <SbHeading level={2} variant="title" id={`${id}-title`}>
            {title}
          </SbHeading>
          {description && (
            <SbText as="p" variant="body" id={descriptionId}>
              {description}
            </SbText>
          )}
          {/* CANCEL first: it takes the focus, and Enter is then harmless. */}
          <SbBox direction="row" gap="xs" justify="end" wrap>
            <SbButton label={messages.confirm.cancel} onClick={onCancel} />
            <SbButton label={confirmLabel} variant="primary" loading={busy} onClick={onConfirm} />
          </SbBox>
        </SbBox>
      </SbSurface>
    </dialog>
  );
}
