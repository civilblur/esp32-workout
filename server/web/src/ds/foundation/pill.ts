import { createContext } from 'react';

import './pill.css';

/** The session pill: a link, in the accent behind a dot, to what runs now; every page shows it. */
export interface SbPill {
  /** Where a top bar cuts a long one, the part from its last `·` stays whole. */
  label: string;
  /** What stands for `label` where a phone's top bar has a back link or an action and no room for it (`B1`).
   * @default undefined */
  shortLabel?: string;
  /** Without it the pill takes no tap: it says what runs, with nothing to open. @default undefined */
  href?: string;
  /** The link's read-out name. */
  ariaLabel: string;
  /** The page shown is the one it opens (marked in the side menu). @default false */
  current?: boolean;
}

/** `SbAppShell`'s pill for the top bar of each `SbPage` in it; none where the side menu shows it (wide). */
export const SbPillContext = createContext<SbPill | undefined>(undefined);
