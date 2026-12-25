/** The rotation as the sessions it gives, in turn (`WebRoutineEditor.dc.html`). */
import { SbBox, SbText } from '../../../ds';
import { copy } from '../../copy';
import type { Turn } from './routineView';

const words = copy.routines;

export function RotationTurns({ turns }: { turns: Turn[] }) {
  if (turns.length === 0) return null;
  return (
    <SbBox as="ul" aria-label={words.rotationOrder} direction="row" gap="xs" align="start" wrap>
      {turns.map((turn, i) => (
        <SbBox as="li" key={i} direction="row" gap="xs" align="start">
          <SbBox direction="column" gap="2xs" align="center">
            <SbBox
              align="center"
              justify="center"
              px="2xs"
              className={`h-11 min-w-11 border ${turn.next ? 'border-sb-accent' : 'border-sb-outline'}`}
            >
              <SbText variant="title" tone={turn.next ? 'accent' : 'default'}>
                {turn.label}
              </SbText>
            </SbBox>
            {turn.next && (
              <SbText variant="label" tone="accent">
                {words.nextTag}
              </SbText>
            )}
          </SbBox>
          <SbBox aria-hidden="true" align="center" className="h-11">
            <SbText variant="body" tone="description">
              {i < turns.length - 1 ? words.then : words.again}
            </SbText>
          </SbBox>
        </SbBox>
      ))}
    </SbBox>
  );
}
