/**
 * PAIR A DEVICE (ruling W32): a code to type on the display, its time left, and the display's name once it has paired.
 * The code lives in this component's state only: closing the layer or leaving the page drops it.
 */
import { useCallback, useEffect, useRef, useState } from 'react';

import { SbBox, SbButton, SbLayer, SbReadout, SbText } from '../../../ds';
import { useApi } from '../../context';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { codeOf, failureText } from './failureText';
import { CODE_MS, formatCountdown, formatPairingCode } from './pairingFormat';

const words = copy.settings;

/** How often the devices are read while the layer waits. */
const POLL_MS = 3000;

/** When the reply with the code arrived, on both of the browser's clocks. */
interface Arrival {
  steady: number;
  wall: number;
}

interface Offer {
  code: string;
  arrivedAt: Arrival;
}

/**
 * Counted from the arrival, so a browser clock that is off changes nothing (W43). The larger of the two: the steady
 * clock may stand still while the computer sleeps, the wall clock may be set back.
 */
const msSince = ({ steady, wall }: Arrival) => Math.max(performance.now() - steady, Date.now() - wall);

interface LayerProps {
  onClose: () => void;
  onPaired: () => void;
}

export function PairingLayer({ onClose, onPaired }: LayerProps) {
  const api = useApi();
  /** `expired`: the code ran out and is dropped. */
  const [offer, setOffer] = useState<Offer | 'expired' | null>(null);
  const [problem, setProblem] = useState<string | null>(null);
  const [paired, setPaired] = useState<string | null>(null);
  const [left, setLeft] = useState(CODE_MS);
  const [attempt, setAttempt] = useState(0);
  /** The devices there at the opening: any other one has just paired. */
  const known = useRef<Set<number> | null>(null);

  useEffect(() => {
    let live = true;
    const ask = async () => {
      // The devices first, so none can pair before they are known.
      known.current ??= new Set((await api.devices()).map((device) => device.id));
      if (!live) return;
      const { code } = await api.issuePairingCode();
      if (!live) return;
      setLeft(CODE_MS);
      setOffer({ code, arrivedAt: { steady: performance.now(), wall: Date.now() } });
    };
    ask().catch((error: unknown) => {
      if (live) setProblem(failureText(codeOf(error)));
    });
    return () => {
      live = false;
    };
  }, [api, attempt]);

  const arrivedAt = offer !== null && offer !== 'expired' ? offer.arrivedAt : null;
  useEffect(() => {
    if (arrivedAt === null) return;
    const clock = setInterval(() => {
      const rest = CODE_MS - msSince(arrivedAt);
      setLeft(rest);
      if (rest <= 0) setOffer('expired');
    }, 1000);
    return () => clearInterval(clock);
  }, [arrivedAt]);

  const expired = offer === 'expired';
  const waiting = offer !== null && paired === null;

  useEffect(() => {
    if (!waiting) return;
    let live = true;
    // Also after the code ran out: a device may have used it in its last seconds.
    const poll = setInterval(() => {
      api.devices().then(
        (devices) => {
          const added = devices.find((device) => !device.revoked && !known.current!.has(device.id));
          if (!live || !added) return;
          live = false;
          setPaired(added.name);
          setOffer(null);
          onPaired();
        },
        // The next one may get through.
        () => {},
      );
    }, POLL_MS);
    return () => {
      live = false;
      clearInterval(poll);
    };
  }, [api, onPaired, waiting]);

  const newCode = useCallback(() => {
    setOffer(null);
    setProblem(null);
    setAttempt((n) => n + 1);
  }, []);

  return (
    <SbLayer open title={words.pair} onClose={onClose}>
      {offer !== null && offer !== 'expired' && (
        <SbBox direction="column" gap="2xs">
          <SbReadout label={words.pairingCode} value={formatPairingCode(offer.code)} tone="accent" />
          <SbText variant="body">{words.typeOnDevice}</SbText>
          <SbText variant="body" tone="description" className="tabular-nums">
            {words.expiresIn(formatCountdown(left))}
          </SbText>
        </SbBox>
      )}
      {expired && <SbText variant="body">{words.expired}</SbText>}
      {problem && <Warning>{problem}</Warning>}
      {(expired || problem) && (
        <SbBox>
          <SbButton label={words.newCode} onClick={newCode} />
        </SbBox>
      )}
      <SbBox role="status">{paired !== null && <SbText variant="title">{words.paired(paired)}</SbText>}</SbBox>
    </SbLayer>
  );
}
