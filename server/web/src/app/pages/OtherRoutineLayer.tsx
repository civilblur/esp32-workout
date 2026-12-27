/**
 * OTHER ROUTINE (`WebDashboard.dc.html`, `other`): a quick choice of the other startable routines, each with its next
 * variant. A row opens that routine's session page, which starts nothing until the first LOG SET.
 */
import { SbLayer, SbText, useSbWidth } from '../../ds';
import type { Routine } from '../../model/records';
import { useSnapshot } from '../../model/ReplicaProvider';
import { nextVariant, variantName } from '../../model/suggestion';
import { copy } from '../copy';
import { hrefOf, openInApp } from '../router';

const words = copy.dashboard.otherRoutine;

interface OtherRoutineLayerProps {
  routines: Routine[];
  open: boolean;
  onClose: () => void;
}

export function OtherRoutineLayer({ routines, open, onClose }: OtherRoutineLayerProps) {
  const snapshot = useSnapshot();
  // The rows run to the layer's edges; their text lines up with its title.
  const row = useSbWidth() === 'phone' ? '-mx-sb-md px-sb-md' : '-mx-sb-lg px-sb-lg';
  return (
    <SbLayer open={open} title={words.title} aria-label={words.label} closeLabel={words.close} onClose={onClose}>
      <ul>
        {routines.map((routine) => {
          const index = nextVariant(snapshot, routine);
          const variant = variantName(routine, index);
          // The space before it is a word's, not the layout's: it is read out too.
          const suffix = ` ${variant}`;
          const href = hrefOf({ name: 'session', routineId: routine.id, variant: index < 0 ? null : index + 1 });
          return (
            <li key={routine.id}>
              <a
                href={href}
                onClick={(event) => openInApp(href, event)}
                aria-label={words.row(routine.name, variant)}
                className={`sb-state-layer sb-state-line flex min-h-[56px] items-center ${row}`}
              >
                <SbText variant="title" className="wrap-anywhere">
                  {routine.name}
                  {variant && (
                    <SbText variant="title" tone="accent">
                      {suffix}
                    </SbText>
                  )}
                </SbText>
              </a>
            </li>
          );
        })}
      </ul>
    </SbLayer>
  );
}
