/**
 * The exercises (`WebExercises.dc.html`): wide, the list beside the selected exercise's editor where both fit, else the
 * editor is a panel over the list (`WebTablet.dc.html`); below 900 px a list page and an editor page. SAVE writes the
 * one record; DELETE also takes it out of the routines.
 */
import { useEffect, useLayoutEffect, useRef, useState } from 'react';

import { SbBox, SbButton, SbConfirm, SbLayer, SbPage, SbText, useSbFits, useSbWidth } from '../../../ds';
import { exerciseWrite, type Exercise } from '../../../model/records';
import { useReplica, useSnapshot } from '../../../model/ReplicaProvider';
import { StaleError, type Snapshot } from '../../../model/replica';
import { cleanName } from '../../../model/text';
import { copy } from '../../copy';
import { hrefOf, redirect, returnTo } from '../../router';
import { useLeaveGuard } from '../../useLeaveGuard';
import { isOfflineError, useSaveWhenBack } from '../../useSaveWhenBack';
import { ExerciseEditor } from './ExerciseEditor';
import { SidePanes } from '../SidePanes';
import { ExerciseList, newExercise } from './ExerciseList';
import {
  deleteExerciseWrites,
  isExerciseDirty,
  newExerciseDraft,
  usedIn,
  validateExercise,
  visibleExercises,
  type ExerciseDraft,
} from './exerciseDraft';

const words = copy.exercises;
const LIST = hrefOf({ name: 'exercises' });
/**
 * The page's column the list and its editor need side by side: the list with each exercise's whole name and muscles
 * line beside the 20rem editor, as two panes with their scrollbars (measured: a muscles line is cut at 968 px). Under
 * it the editor is a panel.
 */
const SIDE_BY_SIDE_PX = 976;

/** What the page holds for one address. */
interface Held {
  /** The exercise's id, `new`, or `''` for none. */
  at: string;
  /** The untouched new exercise of `new`. */
  fresh: ExerciseDraft | null;
  /** The draft while it differs from the record. */
  edit: ExerciseDraft | null;
  /** SAVE was pressed on a draft that cannot be saved: its errors show. */
  tried: boolean;
  problem: 'stale' | 'saveFailed' | 'offline' | 'deleteFailed' | null;
  asking: boolean;
  busy: boolean;
}

const start = (at: string): Held => ({
  at,
  fresh: at === 'new' ? newExerciseDraft() : null,
  edit: null,
  tried: false,
  problem: null,
  asking: false,
  busy: false,
});

const problems = {
  stale: copy.stale,
  saveFailed: copy.saveFailed,
  offline: copy.saveOffline,
  deleteFailed: words.deleteFailed,
};

/** The draft on top of what is stored now: the next SAVE replaces it, its unknown keys kept (W8). */
function rebase(draft: ExerciseDraft, s: Snapshot): ExerciseDraft {
  const record = s.exercises.find((e) => e.id === draft.id);
  if (!record) return draft;
  const { changeNo, changedAtMs, extra, raw } = record;
  return { ...draft, changeNo, changedAtMs, extra, raw };
}

export function ExercisesPage({ id }: { id: string | undefined }) {
  const replica = useReplica();
  const snapshot = useSnapshot();
  const wide = useSbWidth() === 'wide';
  const { ref: splitRef, fits } = useSbFits(SIDE_BY_SIDE_PX);
  // Until the column is measured (before the first paint) neither: nothing is redirected on a guess.
  const sideBySide = wide && fits === true;
  const panel = wide && fits === false;
  const [query, setQuery] = useState('');
  const at = id ?? '';
  const [held, setHeld] = useState(() => start(at));
  if (held.at !== at) setHeld(start(at));

  // The address an answer from the server may still act on.
  const shown = useRef<string | null>(at);
  useEffect(() => {
    shown.current = at;
    return () => {
      shown.current = null;
    };
  }, [at]);

  const recordId = held.fresh?.id ?? id;
  const found = snapshot.exercises.find((e) => e.id === recordId);
  const record: Exercise | undefined = held.fresh || found?.hidden ? undefined : found;
  const draft = held.edit ?? record ?? held.fresh;
  const dirty = held.edit !== null && isExerciseDirty(held.edit, snapshot);
  const { confirm: leaveConfirm } = useLeaveGuard(dirty);

  const first = visibleExercises(snapshot)[0]?.id;
  const missing = id !== undefined && draft === null;
  useLayoutEffect(() => {
    if (missing) redirect(LIST);
    // Side by side the first one is open; a panel opens only when asked for.
    else if (sideBySide && id === undefined && first !== undefined) redirect(hrefOf({ name: 'exercise', id: first }));
  }, [missing, sideBySide, id, first]);
  // Narrowed from side by side to a panel (a rotation, a split view): the panel does not pop up over the list unasked,
  // unless it holds unsaved changes.
  const wasSideBySide = useRef<boolean | null>(null);
  useLayoutEffect(() => {
    if (!sideBySide && !panel) return;
    if (wasSideBySide.current === true && panel && id !== undefined && !dirty && held.fresh === null) redirect(LIST);
    wasSideBySide.current = sideBySide;
  }, [sideBySide, panel, id, dirty, held.fresh]);

  // Side by side, another exercise's editor starts at its top; the list stays where it was scrolled.
  const editorPane = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => {
    if (editorPane.current) editorPane.current.scrollTop = 0;
  }, [at]);

  const patch = (change: Partial<Held>) => setHeld((h) => (h.at === at ? { ...h, ...change } : h));

  const change = (next: ExerciseDraft) => patch({ edit: isExerciseDirty(next, replica.snapshot()) ? next : null });

  const save = () => {
    if (!draft || held.busy) return;
    if (Object.keys(validateExercise(draft)).length > 0) return patch({ tried: true });
    patch({ busy: true, problem: null });
    const sent = draft;
    replica.save([exerciseWrite({ ...sent, name: cleanName(sent.name) })]).then(
      () => {
        // What was typed while the answer was out is still unsaved.
        const newer = (h: Held) => (h.edit === null || h.edit === sent ? null : rebase(h.edit, replica.snapshot()));
        if (at !== 'new') {
          setHeld((h) => (h.at === at ? { ...h, busy: false, tried: false, edit: newer(h) } : h));
        } else if (shown.current === at) {
          setHeld((h) => ({ ...start(sent.id), edit: newer(h) }));
          redirect(hrefOf({ name: 'exercise', id: sent.id }));
        }
      },
      (error: unknown) => {
        const stale = error instanceof StaleError;
        setHeld((h) => {
          if (h.at !== at) return h;
          const edit = stale && h.edit ? rebase(h.edit, replica.snapshot()) : h.edit;
          return { ...h, busy: false, edit, problem: stale ? 'stale' : isOfflineError(error) ? 'offline' : 'saveFailed' };
        });
      },
    );
  };

  // Not saved for want of the server: saved once it answers again (F08).
  useSaveWhenBack(held.problem === 'offline', save);

  const remove = () => {
    if (!record || held.busy) return;
    patch({ busy: true, problem: null });
    replica.save(deleteExerciseWrites(replica.snapshot(), record)).then(
      () => {
        if (shown.current !== at) return;
        patch({ edit: null, asking: false, busy: false });
        redirect(LIST);
      },
      () => patch({ asking: false, busy: false, problem: 'deleteFailed' }),
    );
  };

  const list = (
    <ExerciseList
      snapshot={snapshot}
      query={query}
      onQueryChange={setQuery}
      selectedId={id}
      wide={wide}
      sticky={sideBySide}
    />
  );
  const isNew = held.fresh !== null;
  const title = isNew ? words.newExercise : (record?.name ?? draft?.name ?? words.title);
  const editor = draft && (
    <ExerciseEditor
      snapshot={snapshot}
      draft={draft}
      record={record}
      errors={held.tried ? validateExercise(draft) : {}}
      problem={held.problem && problems[held.problem]}
      onChange={change}
      onDelete={() => patch({ asking: true })}
      wide={wide}
      title={title}
    />
  );
  const actions = draft ? (
    <SbButton
      label={copy.save}
      ariaLabel={isNew ? words.saveNewLabel : words.saveLabel(title)}
      variant="primary"
      disabled={!isNew && !dirty}
      loading={held.busy && !held.asking}
      onClick={save}
    />
  ) : (
    <SbButton
      label={wide ? words.newExercise : words.newShort}
      ariaLabel={words.newExercise}
      iconStart="plus"
      onClick={newExercise}
    />
  );
  const editing = !wide && id !== undefined;
  const status = isNew ? words.newStatus : dirty ? copy.unsaved : undefined;

  return (
    <SbPage
      title={editing ? title : words.title}
      back={editing ? { label: words.back, href: LIST } : undefined}
      titlePlacement="body"
      status={panel ? undefined : status}
      // Wide, NEW is in the list's panel; with the editor as a panel, its SAVE is in the panel's foot.
      actions={(wide && !draft) || panel ? undefined : actions}
      bodyPx={!wide && id === undefined ? 'none' : undefined}
      height={sideBySide ? 'full' : 'auto'}
    >
      {wide ? (
        // Measured whatever it holds: the column's own width.
        <div ref={splitRef} className={sideBySide ? 'min-h-0 flex-1' : undefined}>
          {sideBySide ? (
            <SidePanes
              start={list}
              end={editor}
              startClassName="min-w-0 grow-[999] basis-[30rem]"
              endClassName="min-w-0 grow basis-[20rem]"
              endRef={editorPane}
            />
          ) : (
            list
          )}
        </div>
      ) : editing ? (
        editor
      ) : (
        list
      )}
      <SbLayer
        open={panel && draft !== null}
        side="end"
        title={title}
        // To the list (by Back when it was opened from there): the leave guard asks first if there are unsaved changes.
        onClose={() => returnTo(LIST)}
        footer={
          <SbBox direction="row" gap="md" align="center" justify="end" wrap>
            {status && (
              <SbText variant="body" tone="description" role="status">
                {status}
              </SbText>
            )}
            {actions}
          </SbBox>
        }
      >
        {draft && (
          <ExerciseEditor
            snapshot={snapshot}
            draft={draft}
            record={record}
            errors={held.tried ? validateExercise(draft) : {}}
            problem={held.problem && problems[held.problem]}
            onChange={change}
            onDelete={() => patch({ asking: true })}
            wide
            bare
            title={title}
          />
        )}
      </SbLayer>
      <SbConfirm
        open={held.asking && record !== undefined}
        title={words.deleteTitle(record?.name ?? '')}
        description={words.deleteBody(record ? usedIn(snapshot, record.id) : null)}
        confirmLabel={words.deleteConfirm}
        busy={held.busy}
        onConfirm={remove}
        onCancel={() => patch({ asking: false })}
      />
      {leaveConfirm}
    </SbPage>
  );
}
