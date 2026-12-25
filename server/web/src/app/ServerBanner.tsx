/** How the app says that something went wrong with the server. */
import { useCallback, useSyncExternalStore, type ReactNode } from 'react';

import { SbBox, SbButton, SbIcon, SbText } from '../ds';
import { useReplica } from '../model/ReplicaProvider';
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

export function OfflineNotice({ onRetry }: { onRetry: () => void }) {
  return (
    <SbBox direction="row" gap="md" align="center" justify="between" wrap>
      <Warning>{copy.banner.offline}</Warning>
      <SbButton label={copy.banner.retry} onClick={onRetry} />
    </SbBox>
  );
}

/** The server did not answer the replica: the banner is up. */
export function useServerOffline(): boolean {
  const replica = useReplica();
  const subscribe = useCallback((listener: () => void) => replica.subscribeExchanges(listener), [replica]);
  return useSyncExternalStore(subscribe, () => replica.offline());
}

/** Stays at the foot of the page while the server does not answer the replica. */
export function ServerBanner() {
  const replica = useReplica();
  const offline = useServerOffline();
  if (!offline) return null;
  return (
    <SbBox px="md" py="xs" className="sticky bottom-0 z-[1] border-t border-sb-outline bg-sb-surface">
      <OfflineNotice onRetry={() => void replica.refresh().catch(() => {})} />
    </SbBox>
  );
}
