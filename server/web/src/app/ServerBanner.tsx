/** How the app says that something went wrong with the server. */
import { useCallback, useEffect, useLayoutEffect, useRef, useState, useSyncExternalStore, type ReactNode } from 'react';

import { SbBox, SbButton, SbIcon, SbText } from '../ds';
import { useOutboxState, useReplica } from '../model/ReplicaProvider';
import { checkOfflineShell, opensWithoutServer } from '../pwa/register';
import { copy } from './copy';

/** A warning line, announced when it appears. */
export function Warning({ code, children }: { code?: string; children: ReactNode }) {
  return (
    <SbBox role="alert" data-code={code} direction="row" gap="xs" align="center" className="text-sb-warning">
      <SbIcon name="warning" size="sm" />
      <SbText variant="body" tone="inherit">
        {children}
      </SbText>
    </SbBox>
  );
}

/** One row at every width: the words wrap beside RETRY, so the notice takes no more height than it has to. */
export function OfflineNotice({ onRetry, text = copy.banner.offline }: { onRetry: () => void; text?: string }) {
  return (
    <SbBox direction="row" gap="md" align="center" justify="between">
      <Warning>{text}</Warning>
      <SbButton label={copy.banner.retry} onClick={onRetry} />
    </SbBox>
  );
}

/** The server did not answer the replica, or failed it: the banner is up. */
export function useServerOffline(): boolean {
  const replica = useReplica();
  const subscribe = useCallback((listener: () => void) => replica.subscribeExchanges(listener), [replica]);
  return useSyncExternalStore(subscribe, () => replica.offline());
}

/**
 * Calls `onBack` when the server answers again after the banner was up: a part that read the server on its own reads
 * again, rather than keep saying it can't (the UX review of wave A).
 */
export function useServerBack(onBack: () => void): void {
  const offline = useServerOffline();
  const latest = useRef(onBack);
  useLayoutEffect(() => {
    latest.current = onBack;
  });
  const was = useRef(offline);
  useEffect(() => {
    if (was.current && !offline) latest.current();
    was.current = offline;
  }, [offline]);
}

/** In a page's place while the records have never come: an empty page would read as an empty database. */
export function LoadFailed() {
  const replica = useReplica();
  return <OfflineNotice text={copy.load.failed} onRetry={() => void replica.refresh().catch(() => {})} />;
}

/**
 * While writes wait to be sent, the browser asks before a reload or a close (F03): over plain HTTP no worker keeps the
 * app, so without the server it would not open again until the server is back, and a browser that keeps no outbox
 * (`durable` false) would lose them. A page the worker serves, with the outbox on disk, opens again with them: no
 * question.
 */
export function useUnsentGuard(): void {
  const { waiting, durable } = useOutboxState();
  // Looked at again each time writes start to wait; the answer comes later, so it is drawn again then.
  const [, setShell] = useState(false);
  const pending = waiting > 0;
  useEffect(() => {
    if (pending) void checkOfflineShell().then(setShell);
  }, [pending]);
  const ask = pending && !(durable && opensWithoutServer());
  useEffect(() => {
    if (!ask) return;
    const warn = (event: BeforeUnloadEvent) => event.preventDefault();
    window.addEventListener('beforeunload', warn);
    return () => window.removeEventListener('beforeunload', warn);
  }, [ask]);
}

/**
 * Stays at the foot of the page while the server does not answer the replica, saying what waits in this browser (with
 * no worker: to keep the page open until it is sent), and while it holds writes the server refused. At the foot of the
 * window on a short page too (`mt-auto` in the frame's column). `top`: the session page below the wide width puts it
 * in the room over LOG SET instead, before its list, where its coming moves neither the form nor LOG SET under a finger
 * (the UX review of wave A, the same risk as F01; `SessionForm`'s `banner`).
 */
export function ServerBanner({ placement = 'foot' }: { placement?: 'foot' | 'top' }) {
  const replica = useReplica();
  const offline = useServerOffline();
  const { waiting, refused } = useOutboxState();
  useUnsentGuard();
  if (!offline && refused === 0) return null;
  const waitingText = opensWithoutServer() ? copy.banner.waiting : copy.banner.waitingKeepOpen;
  return (
    // The line spans the page; the words and RETRY stay in the pages' content column (`SbPage`'s padding and width).
    <SbBox
      py="xs"
      data-placement={placement}
      className={
        (placement === 'foot'
          ? 'sticky bottom-0 z-[1] mt-auto flex-none border-t border-sb-outline bg-sb-surface '
          : 'flex-none border-b border-sb-outline bg-sb-surface ') +
        'px-sb-md @min-[600px]/sb-shell:px-sb-lg @min-[1280px]/sb-shell:px-sb-xl'
      }
    >
      <SbBox direction="column" gap="xs" className="mx-auto w-full max-w-sb-page">
        {offline && (
          <OfflineNotice
            text={waiting > 0 ? waitingText(waiting) : copy.banner.offline}
            onRetry={() => void replica.refresh().catch(() => {})}
          />
        )}
        {refused > 0 && <Warning>{copy.banner.refused(refused)}</Warning>}
      </SbBox>
    </SbBox>
  );
}
