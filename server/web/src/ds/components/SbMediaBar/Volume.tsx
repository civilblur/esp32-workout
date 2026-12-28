import { useEffect, useRef, useState, type ChangeEvent } from 'react';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';

const SEGMENTS = 16;
/** How long a volume set shows before Home Assistant's own value comes back, if it says nothing. */
const HELD_MS = 4000;

export interface VolumeProps {
  pct: number | null;
  live: boolean;
  label: string;
  unit: string;
  onVolume: (pct: number) => void;
  showIcon?: boolean;
}

/** MUSIC's volume bar, smaller: 16 rising segments lit up to the volume, a range input over them for a tap or a drag. */
export function Volume({ pct, live, label, unit, onVolume, showIcon = false }: VolumeProps) {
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
