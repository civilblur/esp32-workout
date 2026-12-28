import {
  useEffect,
  useId,
  useLayoutEffect,
  useRef,
  useState,
  type ChangeEvent,
  type HTMLAttributes,
  type KeyboardEvent,
  type Ref,
} from 'react';
import { cx } from '../../foundation/cx';
import { useSbNavigate } from '../../foundation/navigation';
import '../../foundation/stateLayer.css';
import type { SbTone } from '../../foundation/types';
import { useSbWidth } from '../../foundation/width';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import './SbMediaBar.css';

/** One trigger button (GLOSSARY "Trigger record", "Trigger tap"). */
export interface SbMediaBarTrigger {
  /** Its identity, handed back by `onTriggerClick`. */
  key: string;
  /** Its label: shown on the button (where it has room) and its read-out name. */
  label: string;
  /** The workout music one: the music glyph, and first beside the song; the others have the bolt. @default false */
  workoutMusic?: boolean;
  /** Its tap is being sent: pressed, and it takes no second tap. @default false */
  busy?: boolean;
  /** Its last tap was not run: the warn outline, its glyph kept. @default false */
  failed?: boolean;
}

/** What stands in the song's two lines for a while: a trigger tap's outcome, or why a command was not run. */
export interface SbMediaBarStatus {
  title: string;
  description: string;
  /** The colour role of `description`. */
  tone: Extract<SbTone, 'default' | 'description' | 'warning'>;
}

export interface SbMediaBarProps extends Omit<HTMLAttributes<HTMLDivElement>, 'title' | 'children'> {
  /** The region's read-out name ("Music"). */
  label: string;
  /** The song's first line. */
  title: string;
  /** The song's second line, dim. */
  artist: string;
  /** Pause shows while playing, play otherwise. */
  isPlaying: boolean;
  /** Where the track is, for the play ring; `null` when unknown. */
  positionS: number | null;
  /** The track's length; `null` when unknown (the ring stays unlit). */
  durationS: number | null;
  /** 0–100; `null` when unknown. */
  volumePct: number | null;
  /** The media player can be driven. Without it the transport and volume are off and play has no ring. */
  isAvailable: boolean;
  onPrevious: () => void;
  onPlayPause: () => void;
  onNext: () => void;
  /** A volume set by a tap or a drag, sent when it is let go (0–100). */
  onVolume: (pct: number) => void;
  /** The read-out name of the previous-track button. */
  previousLabel: string;
  /** The read-out name of the next-track button. */
  nextLabel: string;
  /** The read-out name of play/pause, saying what it does and where the track is. */
  playLabel: string;
  /** Volume's read-out name, and its label in More music controls. */
  volumeLabel: string;
  /** The sign after the volume's value (`%`). */
  volumeUnit: string;
  /** The read-out name of ⋯ and of the menu it opens (More music controls). */
  menuLabel: string;
  /** The trigger buttons in their order. @default [] */
  triggers?: SbMediaBarTrigger[];
  /** A trigger button was tapped, in the bar or in the menu. @default undefined */
  onTriggerClick?: (key: string) => void;
  /** Home Assistant away: every control is off, the trigger buttons and ⋯ too; on a phone `notice` takes the
   * transport's room. @default false */
  disabled?: boolean;
  /** Why the bar is off, in the song's place, as a link to `noticeHref`. @default undefined */
  notice?: string;
  /** Where `notice` leads. @default undefined */
  noticeHref?: string;
  /** In the song's place for a while (a trigger tap's outcome), before `notice` too: with no media player chosen the
   * trigger buttons still run. @default undefined */
  status?: SbMediaBarStatus;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

/**
 * What fits beside the song on a wide bar, measured with the mockup's sizes (`WebSession.dc.html`): the parts that are
 * always there take their room, a trigger button its glyph, padding and label. A label's width is estimated by its
 * characters (14 px, 0.12em tracking, upper case: 11 px is the widest of the sample's), so the bar needs no second
 * layout pass to decide.
 */
const FIT = {
  transport: 140,
  songMin: 128,
  volume: 188,
  gap: 16,
  more: 44,
  triggerFixed: 58,
  character: 11,
};

const triggerWidth = (label: string) => FIT.triggerFixed + [...label].length * FIT.character;

/** The triggers shown in the bar and the rest, and whether volume is in the bar. */
function layOut(triggers: SbMediaBarTrigger[], wide: boolean, contentPx: number) {
  // WORKOUT MUSIC first, then volume, then the others in their order (RESPONSIVE.md "Media bar").
  const ranked = [...triggers.filter((t) => t.workoutMusic), ...triggers.filter((t) => !t.workoutMusic)];
  if (!wide) {
    // Under 900 px, volume does not fit: neither does anything after it.
    const shown = new Set(ranked.slice(0, 1).filter((t) => t.workoutMusic));
    return { shown, volumeInBar: false };
  }
  let room = contentPx - FIT.transport - FIT.songMin - FIT.volume - 2 * FIT.gap;
  const shown = new Set<SbMediaBarTrigger>();
  for (const [index, trigger] of ranked.entries()) {
    const width = FIT.gap + triggerWidth(trigger.label);
    // The ⋯ needs its room as long as one is left out.
    const moreNeeded = index < ranked.length - 1 ? FIT.gap + FIT.more : 0;
    if (width + moreNeeded > room && !(index === ranked.length - 1 && width <= room)) break;
    shown.add(trigger);
    room -= width;
  }
  return { shown, volumeInBar: true };
}

/** The element's content box width, measured before the first paint and on every resize. */
function useContentWidth(element: { current: HTMLElement | null }) {
  const [width, setWidth] = useState(0);
  useLayoutEffect(() => {
    const node = element.current;
    if (!node) return;
    const observer = new ResizeObserver(([entry]) => {
      if (entry && entry.contentRect.width > 0) setWidth(entry.contentRect.width);
    });
    observer.observe(node);
    return () => observer.disconnect();
  }, [element]);
  return width;
}

const ITEM = '[role="menuitem"], input';
const SEGMENTS = 16;
/** How long a volume set shows before Home Assistant's own value comes back, if it says nothing. */
const HELD_MS = 4000;

/**
 * GLOSSARY "Web media bar": previous, play/pause ringed by the track position, next, the song, then the trigger buttons
 * and volume as far as they fit; the rest in More music controls (⋯), a menu above the bar. 64 px with a line over it.
 */
export function SbMediaBar({
  label,
  title,
  artist,
  isPlaying,
  positionS,
  durationS,
  volumePct,
  isAvailable,
  onPrevious,
  onPlayPause,
  onNext,
  onVolume,
  previousLabel,
  nextLabel,
  playLabel,
  volumeLabel,
  volumeUnit,
  menuLabel,
  triggers = [],
  onTriggerClick,
  disabled = false,
  notice,
  noticeHref,
  status,
  className,
  ref,
  ...rest
}: SbMediaBarProps) {
  const width = useSbWidth();
  const phone = width === 'phone';
  const navigate = useSbNavigate();
  const root = useRef<HTMLDivElement | null>(null);
  const contentWidth = useContentWidth(root);
  const moreButton = useRef<HTMLButtonElement>(null);
  const menuRef = useRef<HTMLDivElement>(null);
  const menuId = useId();
  const volumeLabelId = useId();
  const [asked, setAsked] = useState(false);

  const { shown, volumeInBar } = layOut(triggers, width === 'wide', contentWidth);
  const inMenu = triggers.filter((t) => !shown.has(t));
  const hasMenu = inMenu.length > 0 || !volumeInBar;
  const open = asked && hasMenu && !disabled;
  const live = isAvailable && !disabled;
  // A phone with Home Assistant away: the notice takes the transport's room (the narrowest width's exception).
  const transport = !(phone && disabled);

  // Turned off or emptied while open: it opens shut the next time.
  if (asked && (!hasMenu || disabled)) setAsked(false);

  useEffect(() => {
    if (!open) return;
    menuRef.current?.querySelector<HTMLElement>(ITEM)?.focus();
    const onPointerDown = (event: PointerEvent) => {
      if (!root.current?.contains(event.target as Node)) setAsked(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    return () => document.removeEventListener('pointerdown', onPointerDown);
  }, [open]);

  const setRoot = (element: HTMLDivElement | null) => {
    root.current = element;
    if (typeof ref === 'function') ref(element);
    else if (ref) ref.current = element;
  };

  const close = (focusMore: boolean) => {
    setAsked(false);
    if (focusMore) moreButton.current?.focus();
  };

  const handleKeyDown = (event: KeyboardEvent) => {
    if (!open || event.key !== 'Escape') return;
    event.preventDefault();
    close(true);
  };

  const tap = (trigger: SbMediaBarTrigger, inMenuNow: boolean) => () => {
    if (trigger.busy || disabled) return;
    onTriggerClick?.(trigger.key);
    if (inMenuNow) close(true);
  };

  const progress = positionS !== null && durationS ? Math.min(Math.max(positionS / durationS, 0), 1) : 0;

  const song =
    notice && !status ? (
      <a
        href={noticeHref}
        onClick={noticeHref ? navigate(noticeHref) : undefined}
        data-part="notice"
        className="sb-state-line"
      >
        {notice}
      </a>
    ) : (
      <>
        <SbText variant="body" truncate data-part="title">
          {status ? status.title : title}
        </SbText>
        <SbText
          variant="body"
          tone={status ? status.tone : 'description'}
          truncate={!(phone && status)}
          data-part="description"
          data-tone={status ? status.tone : 'description'}
        >
          {status ? status.description : artist}
        </SbText>
      </>
    );

  return (
    <div
      {...rest}
      ref={setRoot}
      role="region"
      aria-label={label}
      data-component="SbMediaBar"
      data-width={width}
      data-disabled={disabled || undefined}
      data-open={open || undefined}
      className={cx(className)}
      onKeyDown={handleKeyDown}
      onBlur={(event) => {
        // The focus went elsewhere on the page (Tab): the menu is left.
        if (open && event.relatedTarget && !root.current?.contains(event.relatedTarget)) setAsked(false);
      }}
    >
      {transport && (
        <div data-part="transport">
          <button
            type="button"
            data-part="skip"
            className="sb-state-layer"
            aria-label={previousLabel}
            disabled={!live}
            onClick={onPrevious}
          >
            <SbIcon name="previous" />
          </button>
          <button
            type="button"
            data-part="toggle"
            data-playing={String(live && isPlaying)}
            className="sb-state-layer"
            aria-label={playLabel}
            disabled={!live}
            onClick={onPlayPause}
          >
            <svg viewBox="0 0 40 40" aria-hidden="true" data-part="ring-frame">
              {live && (
                <>
                  <circle data-part="track" cx="20" cy="20" r="18" />
                  <circle
                    data-part="ring"
                    data-progress={String(progress)}
                    cx="20"
                    cy="20"
                    r="18"
                    pathLength={1}
                    strokeDasharray={`${progress} 1`}
                  />
                </>
              )}
              <circle data-part="disc" cx="20" cy="20" r="14" />
            </svg>
            <SbIcon name={live && isPlaying ? 'pause' : 'play'} size="sm" />
          </button>
          <button
            type="button"
            data-part="skip"
            className="sb-state-layer"
            aria-label={nextLabel}
            disabled={!live}
            onClick={onNext}
          >
            <SbIcon name="next" />
          </button>
        </div>
      )}
      <div data-part="song" role="status">
        {song}
      </div>
      {triggers
        .filter((t) => shown.has(t))
        .map((trigger) => (
          <button
            key={trigger.key}
            type="button"
            data-part="trigger"
            data-glyph-only={phone || undefined}
            data-failed={trigger.failed || undefined}
            className="sb-state-layer"
            aria-label={phone ? trigger.label : undefined}
            aria-busy={trigger.busy || undefined}
            disabled={disabled}
            onClick={tap(trigger, false)}
          >
            <SbIcon name={trigger.workoutMusic ? 'music' : 'bolt'} />
            {!phone && (
              <SbText variant="label" size="sm" tone="inherit">
                {trigger.label}
              </SbText>
            )}
          </button>
        ))}
      {volumeInBar && (
        <Volume
          pct={volumePct}
          live={live}
          label={volumeLabel}
          unit={volumeUnit}
          onVolume={onVolume}
          showIcon
        />
      )}
      {hasMenu && (
        <button
          ref={moreButton}
          type="button"
          data-part="more"
          className="sb-state-layer"
          aria-label={menuLabel}
          aria-haspopup="menu"
          aria-expanded={open}
          aria-controls={open ? menuId : undefined}
          disabled={disabled}
          onClick={() => setAsked(!open)}
        >
          <SbIcon name="more" />
        </button>
      )}
      {open && (
        <div ref={menuRef} id={menuId} data-part="menu" role="menu" aria-label={menuLabel}>
          {inMenu.map((trigger) => (
            <button
              key={trigger.key}
              type="button"
              role="menuitem"
              data-part="item"
              data-failed={trigger.failed || undefined}
              className="sb-state-layer sb-state-line"
              aria-busy={trigger.busy || undefined}
              onClick={tap(trigger, true)}
            >
              <SbIcon name={trigger.workoutMusic ? 'music' : 'bolt'} />
              <SbText variant="label" size="sm" tone="inherit">
                {trigger.label}
              </SbText>
            </button>
          ))}
          {!volumeInBar && (
            <div data-part="menu-volume" role="group" aria-labelledby={volumeLabelId}>
              <SbText variant="label" size="xs" tone="description" id={volumeLabelId}>
                {volumeLabel}
              </SbText>
              <Volume pct={volumePct} live={live} label={volumeLabel} unit={volumeUnit} onVolume={onVolume} />
            </div>
          )}
        </div>
      )}
    </div>
  );
}

interface VolumeProps {
  pct: number | null;
  live: boolean;
  label: string;
  unit: string;
  onVolume: (pct: number) => void;
  showIcon?: boolean;
}

/** MUSIC's volume bar, smaller: 16 rising segments lit up to the volume, a range input over them for a tap or a drag. */
function Volume({ pct, live, label, unit, onVolume, showIcon = false }: VolumeProps) {
  // The finger's value while it moves and a while after it is let go; Home Assistant's as soon as it says another.
  const [held, setHeld] = useState<number | null>(null);
  const [heldOver, setHeldOver] = useState(pct);
  if (heldOver !== pct) {
    setHeldOver(pct);
    setHeld(null);
  }
  const input = useRef<HTMLInputElement>(null);
  const sendRef = useRef(onVolume);
  useEffect(() => {
    sendRef.current = onVolume;
  });
  // The browser's `change` comes when the value is let go (a drag ended, a key step): one set per move. Without an
  // answer from Home Assistant, its value comes back after a while: the bar shows only what it reports.
  useEffect(() => {
    const element = input.current;
    if (!element) return;
    let timer: ReturnType<typeof setTimeout> | undefined;
    const commit = () => {
      sendRef.current(Number(element.value));
      clearTimeout(timer);
      timer = setTimeout(() => setHeld(null), HELD_MS);
    };
    element.addEventListener('change', commit);
    return () => {
      element.removeEventListener('change', commit);
      clearTimeout(timer);
    };
  }, []);
  const value = held ?? pct;
  const lit = live && value !== null ? Math.round((SEGMENTS * value) / 100) : 0;
  return (
    <div data-part="volume" data-live={live || undefined}>
      {showIcon && <SbIcon name="volume" />}
      <div data-part="segments">
        {Array.from({ length: SEGMENTS }, (_, k) => (
          // The segments rise a pixel each (MUSIC's volume bar): a height per segment, which no token or utility has.
          <span key={k} aria-hidden="true" data-lit={k < lit || undefined} style={{ height: `${4 + k}px` }} />
        ))}
        <input
          ref={input}
          type="range"
          min={0}
          max={100}
          step={1}
          value={value ?? 0}
          aria-label={label}
          disabled={!live}
          onChange={(event: ChangeEvent<HTMLInputElement>) => setHeld(Number(event.target.value))}
        />
      </div>
      <SbText variant="body" tone="inherit" data-part="value" className="tabular-nums">
        {live && value !== null ? `${value} ${unit}` : ''}
      </SbText>
    </div>
  );
}
