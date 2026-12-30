/**
 * The changes channel's Home Assistant frames as last heard (`protocol/README.md` "Changes channel"): the newest
 * `ha_status` and the newest `ha_state` of each entity (the server watches the media player, and the volume
 * control when it is another). `ReplicaProvider` feeds it from its stream, and resets it when the stream is
 * down (what was heard is no longer live); `useHaLive` reads it.
 */
import { createContext } from 'react';

import type { HaMessage } from '../api/stream';
import type { HaStatus } from '../api/types';

export type HaStateMessage = Extract<HaMessage, { type: 'ha_state' }>;

export interface HaFeedState {
  /** `null` until the stream has said. */
  status: HaStatus | null;
  /** By the entity each names: one no longer chosen is stale, and the reader passes it over. */
  states: Readonly<Record<string, HaStateMessage>>;
  /** Which opening of the stream `status` was heard on (counted from 1); `null` before any. A new number with the same
   * status is the first word of a stream opened again. */
  statusOpening: number | null;
}

/** At most this many entities' states are kept: the server sends four at most (the media player, its volume control and
 * volume level, the relative brightness light), and older choices go first. */
const MAX_STATES = 8;

/** The states with `message` as its entity's newest, last in order, so the entity heard of longest ago goes first. */
function withState(states: Readonly<Record<string, HaStateMessage>>, message: HaStateMessage) {
  const others = Object.entries(states).filter(([id]) => id !== message.entityId);
  return Object.fromEntries([...others.slice(-(MAX_STATES - 1)), [message.entityId, message]]);
}

export class HaFeed {
  private current: HaFeedState = { status: null, states: {}, statusOpening: null };
  private openings = 0;
  private readonly listeners = new Set<() => void>();

  /** The stream is open (again). */
  opened(): void {
    this.openings += 1;
  }

  take(message: HaMessage): void {
    this.current =
      message.type === 'ha_status'
        ? { ...this.current, status: message.status, statusOpening: this.openings }
        : { ...this.current, states: withState(this.current.states, message) };
    for (const listener of this.listeners) listener();
  }

  /** The stream is down: nothing heard counts until it is open again and says (its open snapshot does). */
  reset(): void {
    if (this.current.status === null && Object.keys(this.current.states).length === 0) return;
    this.current = { ...this.current, status: null, states: {} };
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
