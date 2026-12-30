/**
 * Home Assistant as the changes channel says it now (plan 6e): the server's connection, and the chosen media player
 * (`ha_settings.media_player`) as the web media bar shows it, its volume the Volume level's (`media_volume_level`,
 * else the Volume control's `media_volume`, when another; GLOSSARY "Media entities"; owner 2026-12-30: a slide sets the
 * Volume control, whether the level follows is the level entity's affair). Only what Home Assistant reported: nothing here guesses what a command will do.
 */
import { useContext, useEffect, useState, useSyncExternalStore } from 'react';

import type { HaStatus } from '../api/types';
import { HaFeedContext, type HaStateMessage } from './haFeed';
import { mediaEntities, readHaSettings } from './haSettings';
import { useSnapshot } from './ReplicaProvider';
import { serverNow } from './serverClock';
import { lightPct } from './webDimming';

/** The chosen media player, from its newest `ha_state`. */
export interface MediaState {
  entityId: string;
  /** Home Assistant's state: `playing`, `paused`, `idle`, `off`, `unavailable`… */
  state: string;
  title: string | null;
  artist: string | null;
  durationS: number | null;
  /** Where the track is now: counted on from Home Assistant's last position while playing, by the server's time. */
  positionS: number | null;
  /** 0–100: the Volume level's level (`null` until it is heard). */
  volumePct: number | null;
}

export interface HaLive {
  /** `null` until the stream has said (GLOSSARY "Home Assistant status"). */
  status: HaStatus | null;
  /** `null` with no media player chosen, or none heard of the chosen one. */
  player: MediaState | null;
}

const TICK_MS = 1000;

const text = (value: unknown) => (typeof value === 'string' && value !== '' ? value : null);
const number = (value: unknown) => (typeof value === 'number' && Number.isFinite(value) ? value : null);

function positionNow(message: HaStateMessage, durationS: number | null): number | null {
  const at = number(message.attributes.media_position);
  if (at === null) return null;
  let position = at;
  const updated = text(message.attributes.media_position_updated_at);
  const updatedMs = updated === null ? NaN : Date.parse(updated);
  if (message.state === 'playing' && Number.isFinite(updatedMs)) position += (serverNow() - updatedMs) / 1000;
  const most = durationS ?? Infinity;
  return Math.floor(Math.min(Math.max(position, 0), most));
}

const volumePctOf = (message: HaStateMessage | null): number | null => {
  const volume = message === null ? null : number(message.attributes.volume_level);
  return volume === null ? null : Math.round(Math.min(Math.max(volume, 0), 1) * 100);
};

/** The media player's state; its volume from `volume` (the Volume level's message), else its own. */
export function mediaState(message: HaStateMessage, volume: HaStateMessage | null = message): MediaState {
  const { attributes } = message;
  const durationS = number(attributes.media_duration);
  return {
    entityId: message.entityId,
    state: message.state,
    title: text(attributes.media_title),
    artist: text(attributes.media_artist),
    durationS,
    positionS: positionNow(message, durationS),
    volumePct: volumePctOf(volume),
  };
}

function useHaFeed() {
  const feed = useContext(HaFeedContext);
  if (feed === null) throw new Error('no ReplicaProvider above');
  return feed;
}

/** The status alone: it redraws only when the status changes, not with the player's position each second. */
export function useHaLiveStatus(): HaStatus | null {
  const feed = useHaFeed();
  return useSyncExternalStore(feed.subscribe, () => feed.read().status);
}

/** Which opening of the changes channel the status was heard on (`HaFeedState.statusOpening`). */
export function useHaLiveStatusOpening(): number | null {
  const feed = useHaFeed();
  return useSyncExternalStore(feed.subscribe, () => feed.read().statusOpening);
}

export function useHaLive(): HaLive {
  const feed = useHaFeed();
  const { status, states } = useSyncExternalStore(feed.subscribe, feed.read);
  const chosen = mediaEntities(readHaSettings(useSnapshot()));
  const message = chosen === null ? null : (states[chosen.player.entityId] ?? null);
  const volume = chosen === null ? null : (states[chosen.level.entityId] ?? null);
  const playing = message?.state === 'playing';
  // Once a second while playing: the position counts on.
  const [, tick] = useState(0);
  useEffect(() => {
    if (!playing) return;
    const timer = setInterval(() => tick((n) => n + 1), TICK_MS);
    return () => clearInterval(timer);
  }, [playing]);
  return { status, player: message && mediaState(message, volume) };
}

/**
 * GLOSSARY "Web relative brightness": the relative brightness light's level now (0 off), from its newest `ha_state`;
 * `null` with no light chosen, none heard, or the light unavailable. With the record's LIGHT'S STRONGEST.
 */
export function useHaLiveLight(): { pct: number | null; strongestPct: number } {
  const feed = useHaFeed();
  const { states } = useSyncExternalStore(feed.subscribe, feed.read);
  const settings = readHaSettings(useSnapshot());
  const id = settings.referenceLight?.entityId ?? '';
  const message = /^light\.[a-z0-9_]+$/.test(id) ? (states[id] ?? null) : null;
  return {
    pct: message === null ? null : lightPct(message.state, message.attributes.brightness),
    strongestPct: settings.referenceMaxPct,
  };
}
