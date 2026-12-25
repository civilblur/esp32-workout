// How the layouts' links reach the app's router: the shell provides it, the shell and pages read it.
import { createContext, useContext, type MouseEvent } from 'react';

export type SbNavigate = (href: string, event: MouseEvent) => void;

export const SbNavigateContext = createContext<SbNavigate | undefined>(undefined);

/** The click handler of an internal link. A modified or middle click stays the browser's (a new tab). */
export function useSbNavigate(): (href: string) => (event: MouseEvent) => void {
  const navigate = useContext(SbNavigateContext);
  return (href) => (event) => {
    const plain = event.button === 0 && !(event.metaKey || event.ctrlKey || event.shiftKey || event.altKey);
    if (plain && !event.defaultPrevented) navigate?.(href, event);
  };
}
