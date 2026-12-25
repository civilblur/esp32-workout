/** The routines list (W21): no mockup, so as the exercise list: a row each, the suggested one tagged NEXT. */
import { SbBox, SbButton, SbCard, SbListRow, SbPage, SbText, useSbWidth } from '../../../ds';
import type { Routine } from '../../../model/records';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { sessionItems, suggestNext } from '../../../model/suggestion';
import { useNow } from '../../context';
import { copy } from '../../copy';
import { hrefOf, navigate, openInApp } from '../../router';
import { typeLabel } from './routineView';

const words = copy.routines;

export function RoutinesPage() {
  const snapshot = useSnapshot();
  const now = useNow();
  const wide = useSbWidth() === 'wide';
  const next = suggestNext(snapshot, now())?.routineId;
  const known = new Set(snapshot.exercises.filter((e) => !e.hidden).map((e) => e.id));
  const routines = snapshot.routines.filter((routine) => !routine.hidden);
  // What one session of it holds, on its first variant.
  const count = (routine: Routine) => sessionItems(routine, 0).filter((item) => known.has(item.exerciseId)).length;

  const rows = (
    <SbBox as="ul" aria-label={words.list} direction="column">
      {routines.map((routine) => {
        const href = hrefOf({ name: 'routine', id: routine.id });
        return (
          <SbBox as="li" key={routine.id}>
            <SbListRow
              href={href}
              onClick={(event) => openInApp(href, event)}
              chevron
              truncate
              label={routine.name}
              badgeLabel={routine.id === next ? words.nextTag : undefined}
              description={words.summary(typeLabel(routine.type), words.exerciseCount(count(routine)))}
            />
          </SbBox>
        );
      })}
    </SbBox>
  );

  return (
    <SbPage
      title={words.title}
      bodyPx="none"
      actions={
        <SbButton
          label={words.newRoutine}
          iconStart="plus"
          onClick={() => navigate(hrefOf({ name: 'routine', id: 'new' }))}
        />
      }
    >
      {routines.length === 0 ? (
        <SbBox px="md">
          <SbText variant="body" tone="description">
            {words.none}
          </SbText>
        </SbBox>
      ) : wide ? (
        <SbCard bodyPy="none">{rows}</SbCard>
      ) : (
        rows
      )}
    </SbPage>
  );
}
