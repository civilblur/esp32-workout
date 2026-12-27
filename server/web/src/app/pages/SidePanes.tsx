/**
 * A list and its editor side by side at the wide width (RESPONSIVE.md "One scroll per page", its one exception): two
 * panes as high as the page leaves, each its own scroller, so picking a row far down never moves the list. The page
 * itself (`SbPage height="full"`) does not scroll, and its header with SAVE stays where it is.
 */
import type { ReactNode, Ref } from 'react';

import { SbBox, SbScroll } from '../../ds';

interface SidePanesProps {
  /** The list. */
  start: ReactNode;
  /** The editor. */
  end: ReactNode;
  /** The list pane's share of the row: its flex classes. */
  startClassName: string;
  endClassName: string;
  /** The editor's scroller, to bring a newly picked row's editor to its top. */
  endRef?: Ref<HTMLDivElement>;
}

/** Room under each pane's end, and for the focus ring along its sides. */
const PANE = 'h-full px-sb-2xs pb-sb-xl';

export function SidePanes({ start, end, startClassName, endClassName, endRef }: SidePanesProps) {
  return (
    // 8 px apart: the list pane's scrollbar and both panes' 4 px add to it, about the cards' usual 24 px.
    <SbBox direction="row" gap="xs" className="-mx-sb-2xs h-full min-h-0">
      <SbScroll data-pane="start" className={`${PANE} ${startClassName}`}>
        {start}
      </SbScroll>
      <SbScroll data-pane="end" viewportRef={endRef} className={`${PANE} ${endClassName}`}>
        {end}
      </SbScroll>
    </SbBox>
  );
}
