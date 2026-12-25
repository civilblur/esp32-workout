/** What DEVICES and ACCOUNTS share (`WebSettings.dc.html`). */
import type { ReactNode } from 'react';

import { SbBox } from '../../../ds';
import { copy } from '../../copy';
import { OfflineNotice } from '../../ServerBanner';

/** One device or account: what it is, and its action at the end. */
export function Row({ children, action }: { children: ReactNode; action: ReactNode }) {
  return (
    <SbBox
      as="li"
      direction="row"
      gap="md"
      align="center"
      justify="between"
      className="min-h-[56px] border-t border-sb-outline last:border-b"
    >
      <SbBox direction="column" className="min-w-0 break-words">
        {children}
      </SbBox>
      <SbBox className="shrink-0">{action}</SbBox>
    </SbBox>
  );
}

/** In a list's place while it has never come: an empty card would read as nothing there. */
export function ListFailed({ onRetry }: { onRetry: () => void }) {
  return <OfflineNotice text={copy.load.failed} onRetry={onRetry} />;
}
