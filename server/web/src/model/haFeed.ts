/**
 * The changes channel's Home Assistant frames as last heard (`protocol/README.md` "Changes channel"): the newest
 * `ha_status` and the newest `ha_state`. `ReplicaProvider` feeds it from its stream, and resets it when the stream is
 * down (what was heard is no longer live); `useHaLive` reads it.
 */
import { createContext } from 'react';

import type { HaMessage } from '../api/stream';
import type { HaStatus } from '../api/types';

export type HaStateMessage = Extract<HaMessage, { type: 'ha_state' }>;

export interface HaFeedState {
  /** `null` until the stream has said. */
  status: HaStatus | null;
  /** Whichever entity it names: a player no longer chosen is stale, and the reader passes it over. */
  state: HaStateMessage | null;
}

export class HaFeed {
  private current: HaFeedState = { status: null, state: null };
  private readonly listeners = new Set<() => void>();

  take(message: HaMessage): void {
    this.current =
      message.type === 'ha_status' ? { ...this.current, status: message.status } : { ...this.current, state: message };
    for (const listener of this.listeners) listener();
  }

  /** The stream is down: nothing heard counts until it is open again and says (its open snapshot does). */
  reset(): void {
    if (this.current.status === null && this.current.state === null) return;
    this.current = { status: null, state: null };
    for (const listener of this.listeners) listener();
  }

  read = (): HaFeedState => this.current;

  subscribe = (listener: () => void): (() => void) => {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  };
}

export const HaFeedContext = createContext<HaFeed | null>(null);
