/** The app's pages on the History API (ruling W13). */
import { useMemo, useSyncExternalStore } from 'react';

import type { StatsRange } from '../api/types';

export type Route =
  | { name: 'dashboard' }
  | { name: 'stats'; range: StatsRange }
  | { name: 'routines' }
  /** `id` is a record's, or `new`. */
  | { name: 'routine'; id: string }
  | { name: 'exercises' }
  /** `id` is a record's, or `new`. */
  | { name: 'exercise'; id: string }
  | { name: 'equipment' }
  | { name: 'settings' }
  | { name: 'more' }
  /**
   * The session page: the running session, or with `routineId` that routine (not started yet unless it is the running
   * session's). `variant` is 1-based; `null` without one, or to take the routine's next.
   */
  | { name: 'session'; routineId: string | null; variant: number | null }
  /** One logged session, by its id. */
  | { name: 'session_detail'; id: string }
  | { name: 'not_found' };

const ranges: readonly StatsRange[] = ['4w', '12w', '6m', '1y', 'all'];
const DEFAULT_RANGE: StatsRange = '12w';
const NOT_FOUND: Route = { name: 'not_found' };

/** The pages of one record, by the folder of their address. */
const byFolder = new Map<string, 'routine' | 'exercise' | 'session_detail'>([
  ['routines', 'routine'],
  ['exercises', 'exercise'],
  ['sessions', 'session_detail'],
]);

/** A variant is a whole number from 1; anything else, or a variant without a routine, is none. */
function parseSession(query: URLSearchParams): Route {
  const routineId = query.get('routine') || null;
  const variant = Number(query.get('variant') ?? '');
  const valid = routineId !== null && Number.isSafeInteger(variant) && variant >= 1;
  return { name: 'session', routineId, variant: valid ? variant : null };
}

// Ids are hex, so no page path holds a dot: the server answers a dotted one with 404 (W15).
export function parseRoute(path: string, search = ''): Route {
  const [first = '', second, ...rest] = path.split('/').filter((part) => part !== '');
  if (rest.length > 0) return NOT_FOUND;
  if (second !== undefined) {
    const name = byFolder.get(first);
    if (name === undefined) return NOT_FOUND;
    let id: string;
    try {
      id = decodeURIComponent(second);
    } catch {
      return NOT_FOUND;
    }
    return { name, id };
  }
  switch (first) {
    case '':
      return { name: 'dashboard' };
    case 'stats': {
      const asked = new URLSearchParams(search).get('range');
      return { name: 'stats', range: ranges.find((range) => range === asked) ?? DEFAULT_RANGE };
    }
    case 'session':
      return parseSession(new URLSearchParams(search));
    case 'routines':
    case 'exercises':
    case 'equipment':
    case 'settings':
    case 'more':
      return { name: first };
    default:
      return NOT_FOUND;
  }
}

export function hrefOf(route: Route): string {
  switch (route.name) {
    case 'dashboard':
      return '/';
    case 'stats':
      return route.range === DEFAULT_RANGE ? '/stats' : `/stats?range=${route.range}`;
    case 'routine':
      return `/routines/${encodeURIComponent(route.id)}`;
    case 'exercise':
      return `/exercises/${encodeURIComponent(route.id)}`;
    case 'session': {
      if (route.routineId === null) return '/session';
      const query = new URLSearchParams({ routine: route.routineId });
      if (route.variant !== null) query.set('variant', String(route.variant));
      return `/session?${query}`;
    }
    case 'session_detail':
      return `/sessions/${encodeURIComponent(route.id)}`;
    case 'not_found':
      return '/not-found';
    default:
      return `/${route.name}`;
  }
}

/** Asked before the page is left; it calls `proceed`, now or never. */
type Blocker = (proceed: () => void) => void;

/** Newest last: a layer's over its page's. */
let blockers: Blocker[] = [];
const listeners = new Set<() => void>();
/** The page shown. While a back or forward is being asked about, the address bar is briefly ahead of it. */
let shown = '';
let shownIndex = 0;
let shownMark: string | null = null;
let replaying = false;
/** A marked entry is being closed: what to do when history has answered. */
let closing: (() => void) | null = null;

const address = () => location.pathname + location.search;
// Each entry is numbered, so a back or forward can be undone by going the same number of steps.
const entryIndex = () => (history.state as { idx?: number } | null)?.idx ?? 0;

// An entry of the same page with something of it open (a sub-view).
const entryMark = () => (history.state as { mark?: string } | null)?.mark ?? null;

/** The mark of the entry shown now, for what finishes later. */
export const currentMark = entryMark;

function show(): void {
  shown = address();
  shownIndex = entryIndex();
  shownMark = entryMark();
  for (const listener of listeners) listener();
}

/**
 * A back or forward has already happened when this hears of it. With unsaved changes it is undone by the same number
 * of steps, asked about, and on LEAVE stepped again (`replaying` lets that one through). An entry this router did not
 * number counts as the first. Between entries of the same address the page stays, so nothing is asked.
 */
function onPopState(): void {
  const steps = entryIndex() - shownIndex;
  const closed = closing;
  closing = null;
  if (replaying || blockers.length === 0 || steps === 0 || address() === shown) {
    replaying = false;
    show();
    closed?.();
    return;
  }
  history.go(-steps);
  leave(() => {
    replaying = true;
    history.go(steps);
  });
}

function subscribe(listener: () => void): () => void {
  if (listeners.size === 0) {
    shown = address();
    shownIndex = entryIndex();
    shownMark = entryMark();
    replaying = false;
    closing = null;
    window.addEventListener('popstate', onPopState);
  }
  listeners.add(listener);
  return () => {
    listeners.delete(listener);
    if (listeners.size === 0) window.removeEventListener('popstate', onPopState);
  };
}

export function useRoute(): Route {
  const href = useSyncExternalStore(subscribe, () => (listeners.size === 0 ? address() : shown));
  return useMemo(() => {
    const [path = '', search] = href.split('?');
    return parseRoute(path, search);
  }, [href]);
}

/** The address's `#` part (`#home-assistant`), read again with every move of the router; `''` without one. */
export function useHash(): string {
  return useSyncExternalStore(subscribe, () => location.hash);
}

/** The shown entry's mark; `null` for the page itself. */
export function useEntryMark(): string | null {
  return useSyncExternalStore(subscribe, () => (listeners.size === 0 ? entryMark() : shownMark));
}

/** An entry of this same page, so that back closes what it opens. */
export function openMark(mark: string): void {
  history.pushState({ idx: entryIndex() + 1, mark }, '', address());
  show();
}

/** The marked entry, now about something else. */
export function replaceMark(mark: string): void {
  history.replaceState({ idx: entryIndex(), mark }, '', address());
  show();
}

/** Goes back from a marked entry, once; `then` runs when the page's own entry is shown, at once without a mark. */
export function closeMark(then: () => void = () => {}): void {
  if (closing) return;
  if (entryMark() === null) return then();
  closing = then;
  history.back();
}

export function block(next: Blocker): () => void {
  blockers = [...blockers, next];
  return () => {
    blockers = blockers.filter((each) => each !== next);
  };
}

/** Runs what would drop the page, after asking everything that holds unsaved changes. */
export function leave(action: () => void): void {
  const ask = (rest: Blocker[]) => {
    const top = rest.at(-1);
    if (top) top(() => ask(rest.slice(0, -1)));
    else action();
  };
  ask(blockers);
}

export function navigate(href: string): void {
  if (href === address()) return;
  leave(() => {
    // `from`: the address this entry was opened from, so `returnTo` can go back to it instead of adding one.
    history.pushState({ idx: entryIndex() + 1, from: address() }, '', href);
    show();
  });
}

/**
 * To `href`: by Back when this entry was opened from it (a panel closed returns to its list, and Back after it does
 * not open the panel again), else as `navigate`. Either way unsaved changes are asked about first.
 */
export function returnTo(href: string): void {
  if ((history.state as { from?: string } | null)?.from === href) history.back();
  else navigate(href);
}

/** In place of this entry, and without asking: for a page that only sends on. */
export function redirect(href: string): void {
  history.replaceState({ idx: entryIndex() }, '', href);
  show();
}

interface LinkClick {
  button: number;
  metaKey: boolean;
  ctrlKey: boolean;
  shiftKey: boolean;
  altKey: boolean;
  preventDefault(): void;
}

/** A link's click, routed in the app. A modified or middle click stays the browser's (a new tab). */
export function openInApp(href: string, event: LinkClick): void {
  if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
  event.preventDefault();
  navigate(href);
}
