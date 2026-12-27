/** How the app says that something went wrong with the server. */
import { useCallback, useSyncExternalStore, type ReactNode } from 'react';

import { SbBox, SbButton, SbIcon, SbText } from '../ds';
import { useOutboxState, useReplica } from '../model/ReplicaProvider';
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

/** In a page's place while the records have never come: an empty page would read as an empty database. */
export function LoadFailed() {
  const replica = useReplica();
  return <OfflineNotice text={copy.load.failed} onRetry={() => void replica.refresh().catch(() => {})} />;
}

/**
 * Stays at the foot of the page while the server does not answer the replica, saying what waits in this browser, and
 * while it holds writes the server refused.
 */
export function ServerBanner() {
  const replica = useReplica();
  const offline = useServerOffline();
  const { waiting, refused } = useOutboxState();
  if (!offline && refused === 0) return null;
  return (
    // The line spans the page; the words and RETRY stay in the pages' content column (`SbPage`'s padding and width).
    <SbBox
      py="xs"
      className={
        'sticky bottom-0 z-[1] flex-none border-t border-sb-outline bg-sb-surface px-sb-md ' +
        '@min-[600px]/sb-shell:px-sb-lg @min-[1280px]/sb-shell:px-sb-xl'
      }
    >
      <SbBox direction="column" gap="xs" className="mx-auto w-full max-w-sb-page">
        {offline && (
          <OfflineNotice
            text={waiting > 0 ? copy.banner.waiting(waiting) : copy.banner.offline}
            onRetry={() => void replica.refresh().catch(() => {})}
          />
        )}
        {refused > 0 && <Warning>{copy.banner.refused(refused)}</Warning>}
      </SbBox>
    </SbBox>
  );
}
