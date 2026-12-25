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
  | { name: 'not_found' };

const ranges: readonly StatsRange[] = ['4w', '12w', '6m', '1y', 'all'];
const DEFAULT_RANGE: StatsRange = '12w';
const NOT_FOUND: Route = { name: 'not_found' };

// Ids are hex, so no page path holds a dot: the server answers a dotted one with 404 (W15).
export function parseRoute(path: string, search = ''): Route {
  const [first = '', second, ...rest] = path.split('/').filter((part) => part !== '');
  if (rest.length > 0) return NOT_FOUND;
  if (second !== undefined) {
    if (first !== 'routines' && first !== 'exercises') return NOT_FOUND;
    let id: string;
    try {
      id = decodeURIComponent(second);
    } catch {
      return NOT_FOUND;
    }
    return { name: first === 'routines' ? 'routine' : 'exercise', id };
  }
  switch (first) {
    case '':
      return { name: 'dashboard' };
    case 'stats': {
      const asked = new URLSearchParams(search).get('range');
      return { name: 'stats', range: ranges.find((range) => range === asked) ?? DEFAULT_RANGE };
    }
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
    case 'not_found':
      return '/not-found';
    default:
      return `/${route.name}`;
  }
}

/** Asked before the page is left; it calls `proceed`, now or never. */
type Blocker = (proceed: () => void) => void;

let blocker: Blocker | null = null;
const listeners = new Set<() => void>();
/** The page shown. While a back or forward is being asked about, the address bar is briefly ahead of it. */
let shown = '';
let shownIndex = 0;
let replaying = false;

const address = () => location.pathname + location.search;
// Each entry is numbered, so a back or forward can be undone by going the same number of steps.
const entryIndex = () => (history.state as { idx?: number } | null)?.idx ?? 0;

function show(): void {
  shown = address();
  shownIndex = entryIndex();
  for (const listener of listeners) listener();
}

/**
 * A back or forward has already happened when this hears of it. With unsaved changes it is undone by the same number
 * of steps, asked about, and on LEAVE stepped again (`replaying` lets that one through). An entry this router did not
 * number counts as the first.
 */
function onPopState(): void {
  const steps = entryIndex() - shownIndex;
  if (replaying || blocker === null || steps === 0) {
    replaying = false;
    show();
    return;
  }
  history.go(-steps);
  blocker(() => {
    replaying = true;
    history.go(steps);
  });
}

function subscribe(listener: () => void): () => void {
  if (listeners.size === 0) {
    shown = address();
    shownIndex = entryIndex();
    replaying = false;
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

/** One blocker at a time: the page's. */
export function block(next: Blocker): () => void {
  blocker = next;
  return () => {
    if (blocker === next) blocker = null;
  };
}

/** Runs what would drop the page, after asking when it holds unsaved changes. */
export function leave(action: () => void): void {
  if (blocker) blocker(action);
  else action();
}

export function navigate(href: string): void {
  if (href === address()) return;
  leave(() => {
    history.pushState({ idx: entryIndex() + 1 }, '', href);
    show();
  });
}

/** In place of this entry, and without asking: for a page that only sends on. */
export function redirect(href: string): void {
  history.replaceState(history.state, '', href);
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
