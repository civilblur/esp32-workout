/**
 * One routine (`WebRoutineEditor.dc.html`): name, short name, type and the exercises in session order, beside the
 * selected exercise and the rotation. SAVE writes the routine and the exercises changed here; below 900 px the same
 * form in one column.
 */
import { useEffect, useLayoutEffect, useRef, useState } from 'react';

import { SbBox, SbButton, SbCard, SbConfirm, SbField, SbPage, SbSegmented, SbText } from '../../../ds';
import { routineWrite, type Exercise } from '../../../model/records';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError, type Snapshot } from '../../../model/replica';
import { sessionMuscles } from '../../../model/suggestion';
import { useNow } from '../../context';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { hrefOf, redirect } from '../../router';
import { Warning } from '../../ServerBanner';
import { useLeaveGuard } from '../../useLeaveGuard';
import { validateExercise } from '../exercises/exerciseDraft';
import { Group } from '../exercises/exerciseFields';
import { ExercisePickerLayer } from './ExercisePickerLayer';
import { RotationLayer } from './RotationLayer';
import {
  addExercise,
  deleteRoutineWrites,
  editExercise,
  isRoutineDirty,
  ROUTINE_TYPES,
  routineDraftWrites,
  setRoutineField,
  startRoutineDraft,
  validateRoutine,
  type RoutineDraft,
} from './routineDraft';
import { RoutineTable } from './RoutineTable';
import { SelectedExercisePanel } from './SelectedExercisePanel';
import { draftSnapshot, draftVariantName, exerciseRows, rotationTurns, typeLabel } from './routineView';

const words = copy.routines;
const LIST = hrefOf({ name: 'routines' });

/** What the page holds for one address. */
interface Held {
  /** The routine's id, or `new`. */
  at: string;
  /** The untouched new routine of `new`. */
  fresh: RoutineDraft | null;
  /** The draft while it differs from the record. */
  edit: RoutineDraft | null;
  /** SAVE was pressed on a draft that cannot be saved: its errors show. */
  tried: boolean;
  problem: 'stale' | 'saveFailed' | 'deleteFailed' | null;
  /** A number is typed and not yet committed. */
  typing: boolean;
  variant: number;
  selected: string | null;
  picking: 'main' | { variant: number } | null;
  rotating: boolean;
  asking: boolean;
  busy: boolean;
}

const start = (at: string, snapshot: Snapshot): Held => ({
  at,
  fresh: at === 'new' ? startRoutineDraft(snapshot, 'new') : null,
  edit: null,
  tried: false,
  problem: null,
  typing: false,
  variant: 0,
  selected: null,
  picking: null,
  rotating: false,
  asking: false,
  busy: false,
});

const problems = { stale: copy.stale, saveFailed: words.saveFailed, deleteFailed: words.deleteFailed };

/** Whether the draft holds anything the record does not: more than `isRoutineDirty`, which drops an empty variant. */
function differs(d: RoutineDraft, s: Snapshot): boolean {
  const record = s.routines.find((r) => r.id === d.routine.id) ?? startRoutineDraft({ ...s, routines: [] }, 'new').routine;
  const data = (routine: RoutineDraft['routine']) => JSON.stringify(routineWrite(routine).data);
  return data(d.routine) !== data(record) || Object.keys(d.exercises).length > 0;
}

/**
 * The draft on top of what is stored now: the next SAVE replaces it, with the unknown keys of the records and of the
 * routine's items as the other writer left them (W8, W9).
 */
function rebase(d: RoutineDraft, s: Snapshot): RoutineDraft {
  const base = <T extends Exercise | RoutineDraft['routine']>(mine: T, stored: T | undefined): T => {
    if (!stored) return mine;
    const { changeNo, changedAtMs, extra, raw } = stored;
    return { ...mine, changeNo, changedAtMs, extra, raw };
  };
  const exercises = Object.fromEntries(
    Object.entries(d.exercises).map(([id, e]) => [id, base(e, s.exercises.find((each) => each.id === id))]),
  );
  const record = s.routines.find((r) => r.id === d.routine.id);
  if (!record) return { ...d, exercises };
  const theirs = <T extends RoutineDraft['routine']['items'][number]>(mine: T[], stored: T[] = []): T[] =>
    mine.map((item) => {
      const same = stored.find((other) =>
        item.kind === 'exercise'
          ? other.kind === 'exercise' && other.exerciseId === item.exerciseId
          : other.kind === item.kind,
      );
      return same ? { ...item, extra: same.extra } : item;
    });
  const routine = {
    ...base(d.routine, record),
    items: theirs(d.routine.items, record.items),
    variants: d.routine.variants.map((items, i) => theirs(items, record.variants[i])),
  };
  return { routine, exercises, isNew: false };
}

export function RoutineEditorPage({ id }: { id: string }) {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const now = useNow();
  const [held, setHeld] = useState(() => start(id, snapshot));
  if (held.at !== id) setHeld(start(id, snapshot));

  // The address an answer from the server may still act on.
  const shown = useRef<string | null>(id);
  useEffect(() => {
    shown.current = id;
    return () => {
      shown.current = null;
    };
  }, [id]);

  const record = held.fresh ? undefined : snapshot.routines.find((r) => r.id === id && !r.hidden);
  const draft: RoutineDraft | null =
    held.edit ?? (record ? { routine: record, exercises: {}, isNew: false } : held.fresh);
  const dirty = held.edit !== null && isRoutineDirty(held.edit, snapshot);
  const unsaved = dirty || held.typing;
  const { confirm: leaveConfirm } = useLeaveGuard(unsaved);

  const missing = draft === null;
  useLayoutEffect(() => {
    if (missing) redirect(LIST);
  }, [missing]);
  if (draft === null) return null;

  const { routine } = draft;
  const patch = (change: Partial<Held>) => setHeld((h) => (h.at === id ? { ...h, ...change } : h));
  const change = (next: RoutineDraft) => patch({ edit: differs(next, replica.snapshot()) ? next : null });

  const view = draftSnapshot(draft, snapshot);
  const variant = Math.min(held.variant, Math.max(routine.variants.length - 1, 0));
  const onScreen = [...exerciseRows(draft, view, 'main'), ...exerciseRows(draft, view, variant)];
  const selectedId = onScreen.find((row) => row.exercise.id === held.selected)?.exercise.id ?? onScreen[0]?.exercise.id;
  const selected = view.exercises.find((e) => e.id === selectedId);
  const errors = held.tried ? validateRoutine(draft) : {};
  const isNew = held.fresh !== null;
  const title = isNew ? words.newRoutine : (record?.name ?? routine.name);
  const { primary, secondary } = sessionMuscles(view, routine, routine.variants.length > 0 ? variant : -1);
  const turns = rotationTurns(snapshot, now());

  const save = () => {
    if (held.busy) return;
    const wrong = validateRoutine(draft);
    if (Object.keys(wrong).length > 0) {
      // The panel shows the errors of the selected one only.
      const exercise = Object.values(draft.exercises).find((e) => Object.keys(validateExercise(e)).length > 0);
      return patch({ tried: true, ...(exercise ? { selected: exercise.id } : {}) });
    }
    patch({ busy: true, problem: null });
    const sent = draft;
    replica.save(routineDraftWrites(sent)).then(
      () => {
        // What was typed while the answer was out is still unsaved.
        const newer = (h: Held) => (h.edit === null || h.edit === sent ? null : rebase(h.edit, replica.snapshot()));
        if (id !== 'new') {
          setHeld((h) => (h.at === id ? { ...h, busy: false, tried: false, edit: newer(h) } : h));
        } else if (shown.current === id) {
          const saved = sent.routine.id;
          setHeld((h) => ({ ...start(saved, replica.snapshot()), edit: newer(h), variant: h.variant }));
          redirect(hrefOf({ name: 'routine', id: saved }));
        }
      },
      (error: unknown) => {
        const stale = error instanceof StaleError;
        setHeld((h) => {
          if (h.at !== id) return h;
          const edit = stale && h.edit ? rebase(h.edit, replica.snapshot()) : h.edit;
          return { ...h, busy: false, edit, problem: stale ? 'stale' : 'saveFailed' };
        });
      },
    );
  };

  const remove = () => {
    if (held.busy) return;
    patch({ busy: true, problem: null });
    replica.save(deleteRoutineWrites(replica.snapshot(), routine.id)).then(
      () => {
        if (shown.current !== id) return;
        patch({ edit: null, typing: false, asking: false, busy: false });
        redirect(LIST);
      },
      () => patch({ asking: false, busy: false, problem: 'deleteFailed' }),
    );
  };

  const addPicked = (exerciseId: string) => {
    change(addExercise(draft, snapshot, exerciseId, held.picking!));
    patch({ picking: null, selected: exerciseId });
  };

  const type = (ROUTINE_TYPES as readonly string[]).includes(routine.type) ? [] : [routine.type];
  const back = { label: words.title, href: LIST };

  return (
    <SbPage
      title={title}
      back={back}
      breadcrumb={back}
      titlePlacement="body"
      media={
        primary.length + secondary.length > 0 && (
          <MuscleIcon
            primary={primary}
            secondary={secondary}
            view="both"
            size={29}
            label={copy.trains([...primary, ...secondary].map((group) => copy.groups[group]).join(', '))}
          />
        )
      }
      status={isNew ? words.newStatus : unsaved ? copy.unsaved : undefined}
      actions={
        <SbButton
          label={copy.save}
          ariaLabel={isNew ? words.saveNewLabel : words.saveLabel(title)}
          variant="primary"
          disabled={!isNew && !unsaved}
          loading={held.busy && !held.asking}
          onClick={save}
        />
      }
    >
      <SbBox direction="row" gap="lg" align="start" wrap>
        <SbBox direction="column" gap="lg" className="min-w-0 grow-[999] basis-[34rem]">
          {held.problem && <Warning>{problems[held.problem]}</Warning>}
          <SbBox direction="row" gap="md" align="start" wrap>
            <SbField label={words.name} error={errors.name} className="grow-[2] basis-56">
              <SbField.Input
                value={routine.name}
                onValueChange={(value) => change(setRoutineField(draft, 'name', value))}
              />
            </SbField>
            <SbField label={words.short} error={errors.short} className="basis-28">
              <SbField.Input
                value={routine.short ?? ''}
                onValueChange={(value) => change(setRoutineField(draft, 'short', value))}
              />
            </SbField>
            <Group label={words.type}>
              <SbSegmented
                label={words.type}
                value={routine.type}
                options={[...ROUTINE_TYPES, ...type].map((value) => ({ value, label: typeLabel(value) }))}
                onValueChange={(value) => change(setRoutineField(draft, 'type', value))}
              />
            </Group>
          </SbBox>
          <RoutineTable
            draft={draft}
            snapshot={view}
            variant={variant}
            selectedId={selectedId}
            onChange={change}
            onVariantChange={(next) => patch({ variant: next })}
            onSelect={(exerciseId) => patch({ selected: exerciseId })}
            onAdd={(to) => patch({ picking: to })}
            onTyping={(typing) => patch({ typing })}
          />
        </SbBox>
        <SbBox direction="column" gap="lg" className="min-w-0 grow basis-80">
          {selected && (
            <SelectedExercisePanel
              key={selected.id}
              snapshot={snapshot}
              exercise={selected}
              tried={held.tried}
              onChange={(exercise) => change(editExercise(draft, snapshot, exercise.id, exercise))}
            />
          )}
          <SbCard title={words.rotation}>
            {turns.length > 0 && (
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
            )}
            <SbBox>
              <SbButton label={words.editRotation} onClick={() => patch({ rotating: true })} />
            </SbBox>
          </SbCard>
          {record && (
            <SbBox>
              <SbButton variant="ghost" label={words.deleteRoutine} onClick={() => patch({ asking: true })} />
            </SbBox>
          )}
        </SbBox>
      </SbBox>
      {held.picking !== null && (
        <ExercisePickerLayer
          title={
            held.picking === 'main'
              ? words.pickExercise
              : words.pickExerciseFor(draftVariantName(routine, held.picking.variant))
          }
          snapshot={view}
          onPick={addPicked}
          onClose={() => patch({ picking: null })}
        />
      )}
      {held.rotating && <RotationLayer onClose={() => patch({ rotating: false })} />}
      <SbConfirm
        open={held.asking && record !== undefined}
        title={words.deleteTitle(record?.name ?? '')}
        description={words.deleteBody}
        confirmLabel={words.deleteRoutine}
        busy={held.busy}
        onConfirm={remove}
        onCancel={() => patch({ asking: false })}
      />
      {leaveConfirm}
    </SbPage>
  );
}
