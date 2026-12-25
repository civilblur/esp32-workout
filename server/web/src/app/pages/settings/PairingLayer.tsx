/**
 * PAIR A DEVICE (ruling W32): a code to type on the display, its time left, and the display's name once it has paired.
 * The code lives in this component's state only: closing the layer or leaving the page drops it.
 */
import { useCallback, useEffect, useRef, useState } from 'react';

import { SbBox, SbButton, SbLayer, SbReadout, SbText } from '../../../ds';
import { useApi, useNow } from '../../context';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { codeOf, failureText } from './failureText';
import { formatCountdown, formatPairingCode } from './pairingFormat';

const words = copy.settings;

/** How often the devices are read while the layer waits. */
const POLL_MS = 3000;

interface Offer {
  code: string;
  expiresAt: number;
}

interface LayerProps {
  onClose: () => void;
  onPaired: () => void;
}

export function PairingLayer({ onClose, onPaired }: LayerProps) {
  const api = useApi();
  const now = useNow();
  const [offer, setOffer] = useState<Offer | null>(null);
  const [problem, setProblem] = useState<string | null>(null);
  const [paired, setPaired] = useState<string | null>(null);
  const [time, setTime] = useState(now);
  const [attempt, setAttempt] = useState(0);
  /** The devices there at the opening: any other one has just paired. */
  const known = useRef<Set<number> | null>(null);

  useEffect(() => {
    let live = true;
    const ask = async () => {
      // The devices first, so none can pair before they are known.
      known.current ??= new Set((await api.devices()).map((device) => device.id));
      if (!live) return;
      const { code, expires_at_ms } = await api.issuePairingCode();
      if (!live) return;
      setTime(now());
      setOffer({ code, expiresAt: expires_at_ms });
    };
    ask().catch((error: unknown) => {
      if (live) setProblem(failureText(codeOf(error)));
    });
    return () => {
      live = false;
    };
  }, [api, now, attempt]);

  const left = offer ? offer.expiresAt - time : 0;
  const expired = offer !== null && left <= 0;
  const waiting = offer !== null && paired === null;

  useEffect(() => {
    if (!waiting) return;
    let live = true;
    const clock = setInterval(() => setTime(now()), 1000);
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
      clearInterval(clock);
      clearInterval(poll);
    };
  }, [api, now, onPaired, waiting]);

  const newCode = useCallback(() => {
    setOffer(null);
    setProblem(null);
    setAttempt((n) => n + 1);
  }, []);

  return (
    <SbLayer open title={words.pair} onClose={onClose}>
      {offer && !expired && (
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
