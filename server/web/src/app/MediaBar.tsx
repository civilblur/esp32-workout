/**
 * The web media bar wired to Home Assistant through the server (GLOSSARY "Web media bar"; plan 6e): what the changes
 * channel says (`useHaLive`), the chosen media player and the trigger buttons from the records, and every tap as
 * `POST /api/v1/ha/actions`: play/pause, next and previous to the Playback control, the volume to the Volume control
 * (each the media player while empty; GLOSSARY "Media entities"). It shows only what Home Assistant reports: nothing turns to "playing" before it says so.
 * Where it sits is `AppFrame`'s (`mediaBarShown`).
 */
import { useEffect, useRef, useState } from 'react';

import { ApiError } from '../api/client';
import type { HaAction, HaStatus } from '../api/types';
import { SbMediaBar, type SbMediaBarStatus, type SbWidth } from '../ds';
import { mediaEntities, readHaSettings, readTriggers } from '../model/haSettings';
import { useSnapshot } from '../model/ReplicaProvider';
import { useHaLive } from '../model/useHaLive';
import { useHaApi } from './context';
import { copy } from './copy';
import { useHaStatus } from './haStatus';
import { HA_SECTION_HREF } from './pages/settings/HomeAssistantSection';

const words = copy.mediaBar;
/** GLOSSARY "Trigger tap": Done shows 2 s, why it failed 4 s; a 503 keeps the bar unreachable as long. */
const DONE_MS = 2000;
const FAILED_MS = 4000;
/** Every line a trigger tap may show under its label: the bar keeps the song room for the widest on one line. */
const STATUS_TEXTS = [words.sending, words.done, words.notRun, words.logInFirst, words.serverAway];

/** A position as m:ss. */
export function clock(seconds: number): string {
  const whole = Math.max(0, Math.floor(seconds));
  return `${Math.floor(whole / 60)}:${String(whole % 60).padStart(2, '0')}`;
}

export interface MediaBarPlace {
  width: SbWidth;
  /** From 1280 px of the shell: the side menu, not the rail. */
  desktop: boolean;
  /** A session runs. */
  running: boolean;
  /**
   * The session page is shown: a routine open, started or not (owner 2026-12-29: "display when you're inside a routine
   * like how you already show it even before a logged set on the board version").
   */
  onSessionPage: boolean;
  /** A media player is chosen. */
  hasPlayer: boolean;
  /** A media player or a trigger button is stored (R19). */
  stored: boolean;
}

/**
 * Where the bar shows (owner 2026-12-27, rulings R6 and R19; RESPONSIVE.md "Media bar"): a phone only on the session
 * page, with a media player chosen (it takes the tab bar's place, the only way between pages elsewhere); a tablet while
 * a session runs and on the session page; a desktop always. The session page counts as soon as a routine is open,
 * before its first set too, as the board (owner 2026-12-29). Tablet and desktop: never while nothing is stored.
 */
export function mediaBarShown({ width, desktop, running, onSessionPage, hasPlayer, stored }: MediaBarPlace): boolean {
  if (width === 'phone') return onSessionPage && hasPlayer;
  if (!stored) return false;
  return (width === 'wide' && desktop) || running || onSessionPage;
}

interface Said extends SbMediaBarStatus {
  /** The trigger button it is about; `null` for a media command. */
  key: string | null;
  failed: boolean;
}

function useTimer() {
  const timer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);
  useEffect(() => () => clearTimeout(timer.current), []);
  return (ms: number, then: () => void) => {
    clearTimeout(timer.current);
    timer.current = setTimeout(then, ms);
  };
}

export function MediaBar() {
  const ha = useHaApi();
  const live = useHaLive();
  const { reply } = useHaStatus();
  const snapshot = useSnapshot();
  const entities = mediaEntities(readHaSettings(snapshot));
  const chosen = entities?.player ?? null;
  const triggers = readTriggers(snapshot);
  // A 503 on a tap turns the whole bar unreachable for FAILED_MS, or until the live status changes (a repeat of the same
  // status does not end it: the server sends ha_status only when its connection changes).
  const [away, setAway] = useState(false);
  const [awayOver, setAwayOver] = useState<HaStatus | null>(live.status);
  if (awayOver !== live.status) {
    setAwayOver(live.status);
    setAway(false);
  }
  const [busy, setBusy] = useState<ReadonlySet<string>>(new Set());
  const [said, setSaid] = useState<Said | null>(null);
  const sayFor = useTimer();
  const awayFor = useTimer();

  const status = away ? 'unreachable' : live.status;
  const disabled = status !== 'connected';
  const envRefused = status === 'logged_out' && reply?.from_env === true && reply.env_error !== null;
  const notice =
    status === 'unreachable'
      ? words.cantReach
      : status === 'logged_out'
        ? envRefused
          ? words.envRefused
          : words.logInFirst
        : status === 'connected' && chosen === null
          ? words.choosePlayer
          : undefined;
  const player = chosen ? live.player : null;
  const available = !disabled && chosen !== null && player?.state !== 'unavailable';
  const isPlaying = player?.state === 'playing';
  const { positionS = null, durationS = null } = player ?? {};
  const known = positionS !== null && durationS !== null;
  const playLabel = !available
    ? words.play
    : isPlaying
      ? known
        ? words.pauseAt(clock(positionS), clock(durationS))
        : words.pause
      : known
        ? words.playAt(clock(positionS), clock(durationS))
        : words.play;
  // Connecting: why every control is off, first, over the chosen player's name.
  const connecting = status === 'connecting';
  const title = connecting ? words.connecting : (player?.title ?? chosen?.name ?? '');
  const artist = connecting
    ? (chosen?.name ?? '')
    : player?.title
      ? (player.artist ?? '')
      : player
        ? (copy.homeAssistant.states[player.state] ?? '')
        : '';

  const send = (action: HaAction, label: string, key: string | null) => {
    if (key !== null) {
      setBusy((now) => new Set(now).add(key));
      setSaid({ key, title: label, description: words.sending, tone: 'description', failed: false });
    }
    ha.act(action).then(
      () => {
        if (key === null) return;
        setSaid({ key, title: label, description: words.done, tone: 'default', failed: false });
        sayFor(DONE_MS, () => setSaid(null));
      },
      (error: unknown) => {
        const code = error instanceof ApiError ? error.status : 0;
        if (code === 503) {
          setSaid(null);
          setAway(true);
          awayFor(FAILED_MS, () => setAway(false));
          return;
        }
        // Only "Home Assistant couldn't run it" is warn, with the button's warn outline (GLOSSARY "Trigger tap"): a
        // missing login is a to-do and a server out of reach says so elsewhere (the server banner), both dim.
        const why: Pick<Said, 'description' | 'tone' | 'failed'> =
          code === 409
            ? { description: words.logInFirst, tone: 'description', failed: false }
            : code === 0
              ? { description: words.serverAway, tone: 'description', failed: false }
              : { description: words.notRun, tone: 'warning', failed: true };
        setSaid({ key, title: label, ...why });
        sayFor(FAILED_MS, () => setSaid(null));
      },
    ).finally(() => {
      if (key === null) return;
      setBusy((now) => {
        const next = new Set(now);
        next.delete(key);
        return next;
      });
    });
  };

  const media = (command: 'play_pause' | 'next' | 'previous') => () => {
    if (entities) send({ action: 'media', entity_id: entities.control.entityId, command }, title, null);
  };

  return (
    <SbMediaBar
      label={words.label}
      title={title}
      artist={artist}
      isPlaying={isPlaying}
      positionS={positionS}
      durationS={durationS}
      volumePct={player?.volumePct ?? null}
      isAvailable={available}
      onPrevious={media('previous')}
      onPlayPause={media('play_pause')}
      onNext={media('next')}
      onVolume={(pct) => {
        if (entities) {
          const volume = { action: 'media', entity_id: entities.volume.entityId, command: 'volume' } as const;
          send({ ...volume, volume_pct: Math.round(pct) }, title, null);
        }
      }}
      previousLabel={words.previous}
      nextLabel={words.next}
      playLabel={playLabel}
      volumeLabel={words.volume}
      volumeUnit={copy.homeAssistant.percent}
      menuLabel={words.more}
      statusTexts={STATUS_TEXTS}
      triggers={triggers.map((t) => ({
        key: t.id,
        label: t.label,
        workoutMusic: t.workoutMusic,
        busy: busy.has(t.id),
        failed: said?.failed === true && said.key === t.id,
      }))}
      onTriggerClick={(key) => {
        const trigger = triggers.find((t) => t.id === key);
        if (trigger && !busy.has(key)) send({ action: 'trigger', entity_id: trigger.entityId }, trigger.label, key);
      }}
      disabled={disabled}
      notice={notice}
      noticeHref={notice ? HA_SECTION_HREF : undefined}
      status={said && !disabled ? said : undefined}
    />
  );
}
