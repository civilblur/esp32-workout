/** Unsaved changes are never dropped without asking (ruling W34). */
import { createElement, useLayoutEffect, useState, type ReactNode } from 'react';

import { SbConfirm } from '../ds';
import { copy } from './copy';
import { block } from './router';

/** While `dirty`, leaving in the app asks first, and so does the browser on reload or close. Render `confirm`. */
export function useLeaveGuard(dirty: boolean): { confirm: ReactNode } {
  const [pending, setPending] = useState<(() => void) | null>(null);

  useLayoutEffect(() => {
    if (!dirty) return;
    const unblock = block((proceed) => setPending(() => proceed));
    const warn = (event: BeforeUnloadEvent) => event.preventDefault();
    window.addEventListener('beforeunload', warn);
    return () => {
      unblock();
      window.removeEventListener('beforeunload', warn);
      setPending(null);
    };
  }, [dirty]);

  const confirm = createElement(SbConfirm, {
    open: pending !== null,
    title: copy.leave.title,
    confirmLabel: copy.leave.leave,
    onConfirm: () => {
      setPending(null);
      pending?.();
    },
    onCancel: () => setPending(null),
  });
  return { confirm };
}
