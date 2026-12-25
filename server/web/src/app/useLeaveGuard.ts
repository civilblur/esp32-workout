/** Unsaved changes are never dropped without asking (ruling W34). */
import { createElement, useCallback, useLayoutEffect, useState, type ReactNode } from 'react';

import { SbConfirm } from '../ds';
import { copy } from './copy';
import { block } from './router';

/**
 * While `dirty`, leaving in the app asks first, and so does the browser on reload or close. Render `confirm`. `ask`
 * does the same for what drops the changes without leaving, such as closing a layer.
 */
export function useLeaveGuard(dirty: boolean): { confirm: ReactNode; ask: (action: () => void) => void } {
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

  const ask = useCallback(
    (action: () => void) => {
      if (dirty) setPending(() => action);
      else action();
    },
    [dirty],
  );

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
  return { confirm, ask };
}
