/**
 * One routine (`WebRoutineEditor.dc.html`): name, short name, type and the exercises in session order, beside the
 * selected exercise and the rotation. Where the two columns do not fit side by side, the selected exercise is a panel
 * over the rows (`WebTablet.dc.html`), an entry of this page in the history as the phone's sub-view is. SAVE writes the
 * routine and the exercises changed here. Below 900 px the same draft shows as `RoutinePhoneEditor`'s rows, with one
 * exercise at a time in a sub-view of this page.
 */
import { useEffect, useLayoutEffect, useRef, useId, useState, type MouseEvent } from 'react';

import {
  SbBox,
  SbButton,
  SbCard,
  SbConfirm,
  SbField,
  SbHeading,
  SbLayer,
  SbPage,
  SbSegmented,
  SbText,
  useSbFits,
  useSbWidth,
} from '../../../ds';
import { routineWrite, type Exercise } from '../../../model/records';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError, type Snapshot } from '../../../model/replica';
import { nextVariant, sessionMuscles } from '../../../model/suggestion';
import { useNow } from '../../context';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { closeMark, hrefOf, openMark, redirect, replaceMark, useEntryMark } from '../../router';
import { Warning } from '../../ServerBanner';
import { useLeaveGuard } from '../../useLeaveGuard';
import { isOfflineError, useSaveWhenBack } from '../../useSaveWhenBack';
import { ExercisePickerLayer } from './ExercisePickerLayer';
import { RotationLayer } from './RotationLayer';
import { RotationTurns } from './RotationTurns';
import { SelectedExerciseBody } from './SelectedExercisePanel';
import {
  addExercise,
  asTaken,
  deleteRoutineWrites,
  editExercise,
  isRoutineDirty,
  ROUTINE_TYPES,
  routineDraftWrites,
  setRoutineField,
  startRoutineDraft,
  validateRoutine,
  withoutUntouched,
  type RoutineDraft,
} from './routineDraft';
import { RoutineItemSubview } from './RoutineItemSubview';
import { RoutinePhoneEditor } from './RoutinePhoneEditor';
import { RoutineTable } from './RoutineTable';
import { SelectedExercisePanel } from './SelectedExercisePanel';
import { SidePanes } from '../SidePanes';
import { draftSnapshot, draftVariantName, exerciseRows, rotationTurns, typeLabel } from './routineView';

const words = copy.routines;
/**
 * The two columns side by side: the rows with a variant row's x in view (measured: 611 px of rows card), the gap and
 * the selected exercise's 18rem (RESPONSIVE.md "Tablet"). Under it the rows scrolled sideways, so the exercise is a
 * panel: at 1024 px beside the menu rail.
 */
const SIDE_BY_SIDE_PX = 928;
/** The history entry of the selected exercise's panel (a row's own key is never this). */
const PANEL_MARK = '#panel';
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
  problem: 'stale' | 'saveFailed' | 'offline' | 'deleteFailed' | null;
  /** A number is typed and not yet committed. */
  typing: boolean;
  variant: number;
  selected: string | null;
  /** Below 900 px: the row or field to give the focus to when the routine's rows show. */
  focus: { key: string } | null;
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
  focus: null,
  picking: null,
  rotating: false,
  asking: false,
  busy: false,
});

const problems = {
  stale: copy.stale,
  saveFailed: copy.saveFailed,
  offline: copy.saveOffline,
  deleteFailed: words.deleteFailed,
};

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

/**
 * What is left unsaved of the draft once `sent` is stored, given the `written` ids. A written record keeps what was
 * done to it since. One that was not written takes the stored version unless it was changed here, and then keeps its
 * old base, so that a change made elsewhere is `stale` at the next SAVE instead of being written over (W6).
 */
function afterSave(edit: RoutineDraft, sent: RoutineDraft, written: Set<string>, s: Snapshot): RoutineDraft {
  // An exercise taken back to what it was has no copy left: it was that of the record the sent one came from.
  const takenBack = Object.values(sent.exercises)
    .filter((e) => written.has(e.id) && !edit.exercises[e.id])
    .map((e) => [e.id, asTaken('exercise', e)] as const);
  const all = { ...edit, exercises: { ...edit.exercises, ...Object.fromEntries(takenBack) } };
  const own = withoutUntouched(all, s);
  const onStored = rebase(all, s);
  const exercises = Object.keys(all.exercises).flatMap((key) => {
    const exercise = written.has(key) ? onStored.exercises[key] : own.exercises[key];
    return exercise ? [[key, exercise] as const] : [];
  });
  return {
    routine: written.has(all.routine.id) ? onStored.routine : own.routine,
    exercises: Object.fromEntries(exercises),
    isNew: onStored.isNew,
  };
}

/** Every row of the main list and of the variants. */
const allRows = (d: RoutineDraft, s: Snapshot) =>
  (['main', ...d.routine.variants.map((_, i) => i)] as const).flatMap((list) => exerciseRows(d, s, list));

export function RoutineEditorPage({ id }: { id: string }) {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const phone = useSbWidth() !== 'wide';
  const { ref: splitRef, fits } = useSbFits(SIDE_BY_SIDE_PX);
  // Until the columns' room is measured (before the first paint) neither, so no history entry is consumed on a guess.
  const sideBySide = !phone && fits === true;
  const panelMode = !phone && fits === false;
  const rotationId = useId();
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

  // Below 900 px one exercise's sub-view is an entry of this page in the history, so back closes it.
  const mark = useEntryMark();
  const open =
    phone && mark !== null && draft
      ? allRows(draft, draftSnapshot(draft, snapshot)).find((row) => row.key === mark)
      : undefined;
  const panelOpen = panelMode && mark === PANEL_MARK && draft !== null;
  // An entry whose row is gone, or left at a width that does not show it, is consumed.
  const decided = phone || fits !== null;
  const orphan = decided && mark !== null && draft !== null && !open && !panelOpen;
  useLayoutEffect(() => {
    if (orphan) closeMark();
  }, [orphan]);

  const page = useRef<HTMLDivElement>(null);
  // Side by side, another selected exercise starts at its pane's top; the rows stay where they were scrolled.
  const selectedPane = useRef<HTMLDivElement>(null);
  const selectedKey = held.selected;
  useLayoutEffect(() => {
    if (selectedPane.current) selectedPane.current.scrollTop = 0;
  }, [selectedKey]);
  const openKey = open?.key;
  // A sub-view starts at its top (jsdom has no scrolling).
  useLayoutEffect(() => {
    if (openKey) page.current?.scrollIntoView?.({ block: 'start' });
  }, [openKey]);

  const missing = draft === null;
  useLayoutEffect(() => {
    if (missing) redirect(LIST);
  }, [missing]);
  // Not saved for want of the server: saved once it answers again (F08). `save` is this render's (hoisted).
  useSaveWhenBack(held.problem === 'offline' && !missing, () => save());
  if (draft === null) return null;

  const { routine } = draft;
  const patch = (change: Partial<Held>) => setHeld((h) => (h.at === id ? { ...h, ...change } : h));
  // While a SAVE is out, what reads as stored may be a change taken back: it is kept until the answer.
  const change = (next: RoutineDraft) =>
    patch({ edit: held.busy || differs(next, replica.snapshot()) ? next : null });

  const view = draftSnapshot(draft, snapshot);
  const variant = Math.min(held.variant, Math.max(routine.variants.length - 1, 0));
  const onScreen = [...exerciseRows(draft, view, 'main'), ...exerciseRows(draft, view, variant)];
  // As a panel, an exercise is selected only while its panel is open: no row stays marked once it closes.
  const chosen = onScreen.find((row) => row.exercise.id === held.selected)?.exercise.id;
  const selectedId = panelMode ? (panelOpen ? chosen : undefined) : (chosen ?? onScreen[0]?.exercise.id);
  const selected = view.exercises.find((e) => e.id === selectedId);
  const errors = held.tried ? validateRoutine(draft) : {};
  const isNew = held.fresh !== null;
  const title = isNew ? words.newRoutine : (record?.name ?? routine.name);
  // The title's icon: what the session on screen trains; below 900 px both variants show, so the next one.
  const session = routine.variants.length === 0 ? -1 : phone ? nextVariant(view, routine) : variant;
  const { primary, secondary } = open ? open.exercise : sessionMuscles(view, routine, session);
  const groups = [...(Array.isArray(primary) ? primary : primary ? [primary] : []), ...secondary];
  const turns = rotationTurns(snapshot, now());

  function save() {
    if (held.busy || draft === null) return;
    const wrong = validateRoutine(draft);
    if (Object.keys(wrong).length > 0) {
      // The panel shows the errors of the selected one only.
      const exercise = draft.exercises[Object.keys(wrong.exercises ?? {})[0] ?? ''];
      const row = exercise && allRows(draft, view).find((each) => each.exercise.id === exercise.id);
      // Below 900 px: to the exercise's sub-view, else back to the routine's rows and the wrong field.
      const field = wrong.name ? 'name' : wrong.short ? 'short' : null;
      const key = row?.key ?? field;
      if (phone) {
        if (!row) closeMark();
        else if (mark === null) openMark(row.key);
        else replaceMark(row.key);
      } else if (panelMode && exercise && mark === null) {
        // As a panel, the wrong exercise's opens.
        openMark(PANEL_MARK);
      }
      return patch({
        tried: true,
        focus: key ? { key } : null,
        ...(exercise ? { selected: exercise.id } : {}),
        ...(row?.ref.list === 'variant' ? { variant: row.ref.variant } : {}),
      });
    }
    const sent = draft;
    const writes = routineDraftWrites(sent, replica.snapshot());
    // Nothing differs from what is stored: a write would only beat a change still on the device (W6).
    if (writes.length === 0) return patch({ edit: null, typing: false, tried: false, problem: null });
    patch({ busy: true, problem: null });
    replica.save(writes).then(
      () => {
        // What was typed while the answer was out is still unsaved.
        const written = new Set(writes.map((write) => write.id));
        const newer = (h: Held) => {
          if (h.edit === null || h.edit === sent) return null;
          const stored = replica.snapshot();
          const next = afterSave(h.edit, sent, written, stored);
          return differs(next, stored) ? next : null;
        };
        if (id !== 'new') {
          setHeld((h) => (h.at === id ? { ...h, busy: false, tried: false, edit: newer(h) } : h));
        } else if (shown.current === id) {
          // A sub-view is closed first: the entry under it is the one that takes the new address.
          closeMark(() => {
            if (shown.current !== id) return;
            const saved = sent.routine.id;
            setHeld((h) => ({ ...start(saved, replica.snapshot()), edit: newer(h), variant: h.variant }));
            redirect(hrefOf({ name: 'routine', id: saved }));
          });
        }
      },
      (error: unknown) => {
        const stale = error instanceof StaleError;
        setHeld((h) => {
          if (h.at !== id) return h;
          const now = replica.snapshot();
          const edit = stale && h.edit ? rebase(withoutUntouched(h.edit, now), now) : h.edit;
          return { ...h, busy: false, edit, problem: stale ? 'stale' : isOfflineError(error) ? 'offline' : 'saveFailed' };
        });
      },
    );
  }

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

  /** Out of the routine from its sub-view: the focus goes to the next row of its list. */
  const removed = (next: RoutineDraft) => {
    if (!open) return;
    const list = open.ref.list === 'main' ? 'main' : open.ref.variant;
    const at = exerciseRows(draft, view, list).findIndex((row) => row.key === open.key);
    const rows = exerciseRows(next, view, list);
    change(next);
    patch({ focus: { key: rows[Math.min(at, rows.length - 1)]?.key ?? `add:${list}` } });
    closeMark();
  };

  const type = (ROUTINE_TYPES as readonly string[]).includes(routine.type) ? [] : [routine.type];
  const here = hrefOf({ name: 'routine', id });
  const back = open ? { label: title, href: here } : { label: words.title, href: LIST };
  // The sub-view's back link points at this very page, so the app goes nowhere: it closes the sub-view, draft kept.
  const closeSubview = (event: MouseEvent) => {
    const link = (event.target as Element).closest('a');
    if (open && event.defaultPrevented && link?.getAttribute('href') === here) {
      closeMark();
    }
  };

  const status = isNew ? words.newStatus : unsaved ? copy.unsaved : undefined;
  // The page's header and the selected exercise's panel (SAVE ROUTINE) share it: it saves the routine and its
  // exercises.
  const saveButton = (label: string) => (
    <SbButton
      label={label}
      ariaLabel={isNew ? words.saveNewLabel : words.saveLabel(title)}
      variant="primary"
      disabled={!isNew && !unsaved}
      loading={held.busy && !held.asking}
      onClick={save}
    />
  );
  const openPanel = (exerciseId: string) => {
    patch({ selected: exerciseId });
    if (mark === null) openMark(PANEL_MARK);
  };

  // The routine's own parts: its fields, its rows, then the rotation and DELETE ROUTINE, which are the routine's too.
  const routineParts = (
    <SbBox direction="column" gap="lg" className="min-w-0">
      {held.problem && <Warning>{problems[held.problem]}</Warning>}
      <SbBox direction="row" gap="md" align="start" wrap>
        <SbField label={words.name} error={errors.name} className="grow-[2] basis-56">
          <SbField.Input value={routine.name} onValueChange={(value) => change(setRoutineField(draft, 'name', value))} />
        </SbField>
        <SbField label={words.short} error={errors.short} className="basis-28">
          <SbField.Input
            value={routine.short ?? ''}
            onValueChange={(value) => change(setRoutineField(draft, 'short', value))}
          />
        </SbField>
        <SbBox direction="column" gap="2xs">
          {/* The switch is named; the caption is for the eye. */}
          <SbText variant="label" tone="description" aria-hidden="true">
            {words.type}
          </SbText>
          <SbSegmented
            label={words.type}
            value={routine.type}
            options={[...ROUTINE_TYPES, ...type].map((value) => ({ value, label: typeLabel(value) }))}
            onValueChange={(value) => change(setRoutineField(draft, 'type', value))}
          />
        </SbBox>
      </SbBox>
      <RoutineTable
        draft={draft}
        snapshot={view}
        variant={variant}
        selectedId={selectedId}
        onChange={change}
        onVariantChange={(next) => patch({ variant: next })}
        onSelect={(exerciseId) => patch({ selected: exerciseId })}
        onOpen={panelMode ? openPanel : undefined}
        onAdd={(to) => patch({ picking: to })}
        onTyping={(typing) => patch({ typing })}
      />
      <SbCard title={words.rotation}>
        <RotationTurns turns={turns} />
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
  );

  return (
    <SbPage
      ref={page}
      onClick={closeSubview}
      title={open ? open.exercise.name : title}
      back={back}
      breadcrumb={back}
      titlePlacement="body"
      media={
        groups.length > 0 && (
          <MuscleIcon
            primary={primary}
            secondary={secondary}
            view="both"
            size={phone ? 48 : 29}
            label={copy.trains(groups.map((group) => copy.groups[group]).join(', '))}
          />
        )
      }
      status={status}
      actions={saveButton(copy.save)}
      height={sideBySide ? 'full' : 'auto'}
    >
      {phone && held.problem && <Warning>{problems[held.problem]}</Warning>}
      {!phone ? (
        // Measured whatever it holds: the page column's own width. Side by side, the routine's parts and the selected
        // exercise are panes that each scroll; as a panel, the routine's parts are the page.
        <div ref={splitRef} className={sideBySide ? 'min-h-0 flex-1' : undefined}>
          {sideBySide ? (
            <SidePanes
              start={routineParts}
              end={
                selected && (
                  <SelectedExercisePanel
                    key={selected.id}
                    snapshot={snapshot}
                    exercise={selected}
                    tried={held.tried}
                    onChange={(exercise) => change(editExercise(draft, snapshot, exercise.id, exercise))}
                  />
                )
              }
              startClassName="min-w-0 grow-[999] basis-[34rem]"
              endClassName="min-w-0 grow basis-72"
              endRef={selectedPane}
            />
          ) : (
            routineParts
          )}
        </div>
      ) : open ? (
        <RoutineItemSubview
          key={open.key}
          draft={draft}
          snapshot={snapshot}
          row={open}
          tried={held.tried}
          onChange={change}
          onExerciseChange={(exercise) => change(editExercise(draft, snapshot, exercise.id, exercise))}
          onRemoved={removed}
        />
      ) : (
        <>
          <RoutinePhoneEditor
            draft={draft}
            snapshot={view}
            errors={errors}
            focus={held.focus}
            onChange={change}
            onOpen={(key) => {
              patch({ focus: { key } });
              openMark(key);
            }}
            onAdd={(to) => patch({ picking: to })}
          />
          <SbBox as="section" aria-labelledby={rotationId} direction="column" gap="sm">
            <SbHeading level={2} id={rotationId}>
              {words.rotation}
            </SbHeading>
            <RotationTurns turns={turns} />
            <SbBox>
              <SbButton label={words.editRotation} onClick={() => patch({ rotating: true })} />
            </SbBox>
          </SbBox>
          {record && (
            <SbBox>
              <SbButton
                variant="ghost"
                label={words.deleteRoutine}
                ariaLabel={words.deleteLabel(record.name)}
                onClick={() => patch({ asking: true })}
              />
            </SbBox>
          )}
        </>
      )}
      <SbLayer
        open={panelOpen && selected !== undefined}
        side="end"
        title={selected?.name ?? ''}
        // Back to the rows (the entry before the panel's): nothing is thrown away, the draft is the routine's.
        onClose={() => closeMark()}
        footer={
          <SbBox direction="row" gap="md" align="center" justify="end" wrap>
            {status && (
              <SbText variant="body" tone="description" role="status">
                {status}
              </SbText>
            )}
            {saveButton(words.saveRoutine)}
          </SbBox>
        }
      >
        {selected && (
          <SelectedExerciseBody
            key={selected.id}
            snapshot={snapshot}
            exercise={selected}
            tried={held.tried}
            onChange={(exercise) => change(editExercise(draft, snapshot, exercise.id, exercise))}
          />
        )}
      </SbLayer>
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
