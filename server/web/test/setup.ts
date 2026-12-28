import '@testing-library/jest-dom/vitest';
import { act } from 'react';
import type { MockInstance } from 'vitest';

import { FakeSocket } from './fakeSocket';

const LIGHT_QUERY = '(prefers-color-scheme: light)';
const MOTION_QUERY = '(prefers-reduced-motion: no-preference)';
const DEFAULT_WIDTH = 1280;

let prefersLight = false;
/** Off by default: a test without it sees no motion, as the reduced-motion walk does. */
let prefersMotion = false;
let width = DEFAULT_WIDTH;
const mediaListeners = new Map<(event: MediaQueryListEvent) => void, string>();
const resizeObservers = new Set<TestResizeObserver>();

function matches(query: string): boolean {
  if (query === LIGHT_QUERY) return prefersLight;
  if (query === MOTION_QUERY) return prefersMotion;
  const minWidth = /^\(min-width: (\d+)px\)$/.exec(query);
  return minWidth !== null && width >= Number(minWidth[1]);
}

/** Changes what `prefers-color-scheme: light` answers and tells the listeners. */
export function setPrefersLight(value: boolean): void {
  prefersLight = value;
  act(tellMediaListeners);
}

/** Changes what `prefers-reduced-motion: no-preference` answers (motion on). */
export function setPrefersMotion(value: boolean): void {
  prefersMotion = value;
  act(tellMediaListeners);
}

function tellMediaListeners(): void {
  for (const [listener, query] of mediaListeners) {
    listener({ matches: matches(query), media: query } as MediaQueryListEvent);
  }
}

window.matchMedia = (query: string): MediaQueryList => {
  const add = (listener: (event: MediaQueryListEvent) => void) => mediaListeners.set(listener, query);
  const remove = (listener: (event: MediaQueryListEvent) => void) => mediaListeners.delete(listener);
  return {
    get matches() {
      return matches(query);
    },
    media: query,
    onchange: null,
    addEventListener: (_type: string, listener: (event: MediaQueryListEvent) => void) => add(listener),
    removeEventListener: (_type: string, listener: (event: MediaQueryListEvent) => void) => remove(listener),
    addListener: add,
    removeListener: remove,
    dispatchEvent: () => true,
  } as MediaQueryList;
};

/** Every observed element reports the same width: the one set by `setTestWidth`. */
class TestResizeObserver implements ResizeObserver {
  private readonly targets = new Set<Element>();

  constructor(private readonly callback: ResizeObserverCallback) {}

  observe(target: Element): void {
    this.targets.add(target);
    resizeObservers.add(this);
    this.report([target]);
  }

  unobserve(target: Element): void {
    this.targets.delete(target);
  }

  disconnect(): void {
    this.targets.clear();
    resizeObservers.delete(this);
  }

  report(targets: Iterable<Element> = this.targets): void {
    const size = [{ inlineSize: width, blockSize: 0 }];
    const entries = [...targets].map(
      (target): ResizeObserverEntry => ({
        target,
        contentRect: { x: 0, y: 0, top: 0, left: 0, right: width, bottom: 0, width, height: 0 } as DOMRectReadOnly,
        borderBoxSize: size,
        contentBoxSize: size,
        devicePixelContentBoxSize: size,
      }),
    );
    if (entries.length > 0) this.callback(entries, this);
  }
}

window.ResizeObserver = TestResizeObserver;

// jsdom's own would try to connect, and report the failure.
window.WebSocket = FakeSocket as unknown as typeof WebSocket;

export function setTestWidth(px: number): void {
  width = px;
  // The width provider's first render reads it, before any element is measured.
  window.innerWidth = px;
  act(() => {
    tellMediaListeners();
    for (const observer of resizeObservers) observer.report();
  });
}

// jsdom has the element but not its methods.
if (typeof HTMLDialogElement.prototype.showModal !== 'function') {
  HTMLDialogElement.prototype.show = function show(this: HTMLDialogElement) {
    this.open = true;
  };
  HTMLDialogElement.prototype.showModal = function showModal(this: HTMLDialogElement) {
    this.open = true;
  };
  HTMLDialogElement.prototype.close = function close(this: HTMLDialogElement, returnValue?: string) {
    if (!this.open) return;
    this.open = false;
    if (returnValue !== undefined) this.returnValue = returnValue;
    this.dispatchEvent(new Event('close'));
  };
}

let consoleError: MockInstance<typeof console.error>;

beforeEach(() => {
  consoleError = vi.spyOn(console, 'error');
});

afterEach(() => {
  const calls = [...consoleError.mock.calls];
  consoleError.mockRestore();
  prefersLight = false;
  prefersMotion = false;
  width = DEFAULT_WIDTH;
  window.innerWidth = DEFAULT_WIDTH;
  mediaListeners.clear();
  resizeObservers.clear();
  FakeSocket.made = [];
  localStorage.clear();
  if (calls.length > 0) {
    throw new Error(`console.error was called:\n${calls.map((call) => call.map(String).join(' ')).join('\n')}`);
  }
});
