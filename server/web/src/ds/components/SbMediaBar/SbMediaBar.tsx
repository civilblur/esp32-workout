import { useEffect, useId, useRef, useState, type HTMLAttributes, type KeyboardEvent, type Ref } from 'react';
import { cx } from '../../foundation/cx';
import { useSbNavigate } from '../../foundation/navigation';
import '../../foundation/stateLayer.css';
import type { SbTone } from '../../foundation/types';
import { useSbWidth } from '../../foundation/width';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import { useBarLayout } from './layOut';
import './SbMediaBar.css';
import { Volume } from './Volume';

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
  /** The lines `status` may show: on a wide bar the song keeps room for the widest on one line, and a trigger button
   * that would leave it less goes into ⋯. @default [] */
  statusTexts?: string[];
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

const ITEM = '[role="menuitem"]';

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
  statusTexts = [],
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
  const measure = useRef<HTMLDivElement>(null);
  const moreButton = useRef<HTMLButtonElement>(null);
  const menuRef = useRef<HTMLDivElement>(null);
  const menuId = useId();
  const volumeLabelId = useId();
  const [asked, setAsked] = useState(false);

  const wide = width === 'wide';
  const { shown, volumeInBar, glyphs } = useBarLayout(root, measure, triggers, wide, statusTexts, phone);
  const hasMenu = triggers.some((t) => !shown.has(t)) || !volumeInBar;
  // Off, the trigger buttons leave the bar: `notice` takes their room, on one line (as a phone's takes the transport's).
  const inBar = triggers.filter((t) => shown.has(t) && !disabled);
  const inMenu = triggers.filter((t) => !shown.has(t));
  const open = asked && hasMenu && !disabled;
  const live = isAvailable && !disabled;
  // A phone with Home Assistant away: the notice takes the transport's room (the narrowest width's exception).
  const transport = !(phone && disabled);

  // Turned off or emptied while open: it opens shut the next time.
  if (asked && (!hasMenu || disabled)) setAsked(false);

  useEffect(() => {
    if (!open) return;
    // The first trigger in it, else volume.
    menuRef.current?.querySelector<HTMLElement>(`${ITEM}, input`)?.focus();
    // Any press outside the menu closes it (the rest of the bar too); ⋯ toggles it itself.
    const onPointerDown = (event: PointerEvent) => {
      const target = event.target as Node;
      if (!menuRef.current?.contains(target) && !moreButton.current?.contains(target)) setAsked(false);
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

  // DESIGN-LANGUAGE "Menus", as SbSplitButton: Escape closes; the arrow keys, Home and End move between its triggers.
  // On volume they are the slider's own.
  const handleKeyDown = (event: KeyboardEvent) => {
    if (!open) return;
    if (event.key === 'Escape') {
      event.preventDefault();
      close(true);
      return;
    }
    const items = Array.from(menuRef.current?.querySelectorAll<HTMLElement>(ITEM) ?? []);
    const at = items.indexOf(document.activeElement as HTMLElement);
    if (at < 0) return;
    const targets: Record<string, number> = { ArrowDown: at + 1, ArrowUp: at - 1, Home: 0, End: items.length - 1 };
    const next = targets[event.key];
    if (next === undefined) return;
    event.preventDefault();
    items[(next + items.length) % items.length]?.focus();
  };

  // A trigger run closes the menu, from the bar or from it.
  const tap = (trigger: SbMediaBarTrigger, inMenuNow: boolean) => () => {
    if (trigger.busy || disabled) return;
    onTriggerClick?.(trigger.key);
    close(inMenuNow);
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
      {inBar.map((trigger) => {
        const glyphOnly = glyphs.has(trigger);
        return (
          <button
            key={trigger.key}
            type="button"
            data-part="trigger"
            data-glyph-only={glyphOnly || undefined}
            data-failed={trigger.failed || undefined}
            className="sb-state-layer"
            aria-label={glyphOnly ? trigger.label : undefined}
            // Two bolts look alike: a pointer's hover names the one under it.
            title={glyphOnly ? trigger.label : undefined}
            aria-busy={trigger.busy || undefined}
            onClick={tap(trigger, false)}
          >
            <SbIcon name={trigger.workoutMusic ? 'music' : 'bolt'} />
            {!glyphOnly && (
              <SbText variant="label" size="sm" tone="inherit">
                {trigger.label}
              </SbText>
            )}
          </button>
        );
      })}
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
      {width === 'wide' && (
        // Every trigger button drawn hidden, for its width (`useBarLayout`).
        <div ref={measure} data-part="measure" aria-hidden="true">
          {triggers.map((trigger) => (
            <span key={trigger.key} data-part="trigger" data-label={trigger.label}>
              <SbIcon name={trigger.workoutMusic ? 'music' : 'bolt'} />
              <SbText variant="label" size="sm" tone="inherit">
                {trigger.label}
              </SbText>
            </span>
          ))}
          {/* Drawn from `data-text` by the style sheet: the words are no text of the page (no second match for them). */}
          {statusTexts.map((text) => (
            <SbText key={text} variant="body" data-part="status-text" data-text={text}>
              {null}
            </SbText>
          ))}
        </div>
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
