import { useLayoutEffect, useRef, useState, type KeyboardEvent, type SyntheticEvent } from 'react';
import './modal.css';
import { leaveGhost } from './motion';

const FOCUSABLE = 'button:not(:disabled), [href], input:not(:disabled), select, textarea, [tabindex]:not([tabindex="-1"])';

/**
 * The behaviour of a modal `<dialog>` that is mounted only while open. `showModal` keeps the focus inside and the page
 * behind inert; unmounting gives the focus back to what had it. Every way the browser has of closing it (Escape, the
 * back gesture) only asks: `onDismiss` is called and the owner decides by unmounting. With motion on, a copy of it
 * fades out as it goes (`leaveGhost`).
 */
export function useModalDialog(onDismiss: () => void) {
  const ref = useRef<HTMLDialogElement>(null);
  const closing = useRef(false);
  // Read while rendering: an `autoFocus` inside would have taken the focus by the time of the effect.
  const [opener] = useState(() => document.activeElement);

  useLayoutEffect(() => {
    const dialog = ref.current!;
    const parent = dialog.parentNode;
    closing.current = false;
    dialog.showModal();
    if (!dialog.contains(document.activeElement)) dialog.querySelector<HTMLElement>(FOCUSABLE)?.focus();
    return () => {
      closing.current = true;
      leaveGhost(dialog, parent);
      dialog.close();
      if (opener instanceof HTMLElement && opener.isConnected) opener.focus();
    };
  }, [opener]);

  // A dialog inside this one reports to its own: React lets all three events bubble.
  return {
    ref,
    'aria-modal': true,
    onKeyDown: (event: KeyboardEvent<HTMLDialogElement>) => {
      if (event.key !== 'Escape' || event.defaultPrevented || event.nativeEvent.isComposing) return;
      if ((event.target as Element).closest('dialog') !== event.currentTarget) return;
      event.preventDefault();
      onDismiss();
    },
    onCancel: (event: SyntheticEvent<HTMLDialogElement>) => {
      if (event.target !== event.currentTarget) return;
      event.preventDefault();
      onDismiss();
    },
    // The browser closed it anyway (a second Escape may not be cancelled).
    onClose: (event: SyntheticEvent<HTMLDialogElement>) => {
      if (event.target !== event.currentTarget || event.currentTarget.open || closing.current) return;
      onDismiss();
    },
  } as const;
}
