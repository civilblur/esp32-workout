/**
 * One logged session (`WebSessionDetail.dc.html`), opened from the Stats log: its sets by exercise, each to HIDE or
 * UNHIDE, and a visible one to correct. The editor stands beside the list where both fit, else it is a panel over the
 * list (`WebTablet.dc.html`); below 900 px it is a sub-view of this page. The open set is an entry of the page's
 * history, so back closes it. HIDE, UNHIDE and SAVE write through the web outbox (WS5, WS19).
 */
import { useEffect, useLayoutEffect, useRef, useState, type MouseEvent } from 'react';

import { SbBadge, SbBox, SbButton, SbHeading, SbIcon, SbLayer, SbPage, SbText, useSbFits, useSbWidth } from '../../../ds';
import type { LoggedSet } from '../../../model/records';
import { useOutbox, useOutboxState, useSnapshot } from '../../../model/ReplicaProvider';
import { correction } from '../../../model/session';
import { copy } from '../../copy';
import { formatTime } from '../../dates';
import { closeMark, currentMark, hrefOf, openMark, replaceMark, useEntryMark } from '../../router';
import { useLeaveGuard } from '../../useLeaveGuard';
import { NotFoundPage } from '../NotFoundPage';
import { sessionDetail, sessionHead, type SetGroup } from './sessionDetailModel';
import { setDetail, SetEditorCard, SetEditorView, SetFields, SetSave, type SetNumbers } from './SetEditor';

const words = copy.sessionDetail;
const STATS = hrefOf({ name: 'stats', range: '12w' });
/**
 * The page's column the list and the editor need side by side: a set's whole row with HIDDEN and UNHIDE (26rem), the
 * gap and the editor's 20rem (RESPONSIVE.md "Tablet").
 */
const SIDE_BY_SIDE_PX = 800;

/** The correction under way: its set, what differs from it, and whether SAVE is out. */
interface Held {
  setId: string | null;
  draft: SetNumbers | null;
  saving: boolean;
}

const NONE: Held = { setId: null, draft: null, saving: false };

const differs = (set: LoggedSet, draft: SetNumbers) => set.weightG !== draft.weightG || set.reps !== draft.reps;

export function SessionDetailPage({ id }: { id: string }) {
  const snapshot = useSnapshot();
  const outbox = useOutbox();
  const { ready } = useOutboxState();
  const wide = useSbWidth() === 'wide';
  const { ref: splitRef, fits } = useSbFits(SIDE_BY_SIDE_PX);
  const sideBySide = wide && fits === true;
  const panel = wide && fits === false;
  const mark = useEntryMark();
  const [held, setHeld] = useState(NONE);

  const find = (setId: string | null) => snapshot.sets.find((set) => set.id === setId && set.sessionId === id);
  const heldSet = find(held.setId);
  const dirty = held.draft !== null && heldSet !== undefined && differs(heldSet, held.draft);
  const { confirm: leaveConfirm, ask } = useLeaveGuard(dirty);

  const marked = find(mark);
  // A hidden set opens no editor; one hidden under unsaved changes stays, so they are not dropped.
  const open = marked && (!marked.hidden || (held.setId === mark && (dirty || held.saving))) ? marked : undefined;
  const draft = open && held.setId === open.id ? held.draft : null;

  // An entry whose set is gone or hidden is consumed. A pending set shows only after the outbox's first read.
  const orphan = ready && mark !== null && !open;
  useLayoutEffect(() => {
    if (orphan) closeMark();
  }, [orphan]);

  const discard = () => {
    setHeld(NONE);
    closeMark();
  };
  // Back has closed the editor under unsaved changes (the address is the same, so the router asked nothing).
  useLayoutEffect(() => {
    if (mark !== null || !dirty || held.setId === null) return;
    openMark(held.setId);
    ask(() => {
      setHeld(NONE);
      closeMark();
    });
  }, [mark, dirty, held.setId, ask]);

  // Narrowed from side by side to a panel: it does not pop up over the list unasked, unless it holds unsaved changes.
  const wasSideBySide = useRef<boolean | null>(null);
  useLayoutEffect(() => {
    if (!sideBySide && !panel) return;
    if (wasSideBySide.current === true && panel && !dirty) closeMark();
    wasSideBySide.current = sideBySide;
  }, [sideBySide, panel, dirty]);

  // The editor closed: the focus goes back to its row.
  const root = useRef<HTMLDivElement>(null);
  const last = useRef<string | undefined>(undefined);
  const openId = open?.id;
  useEffect(() => {
    const was = last.current;
    last.current = openId;
    if (was !== undefined && openId === undefined) {
      root.current?.querySelector<HTMLElement>(`[data-row="${CSS.escape(was)}"]`)?.focus();
    }
  }, [openId]);

  const detail = sessionDetail(snapshot, id);
  // It may exist only as a pending write, which shows after the outbox's first read.
  if (!detail) return ready ? <NotFoundPage /> : null;
  const { session, groups } = detail;
  const head = sessionHead(snapshot, session);

  const write = (writes: Parameters<typeof outbox.enqueue>[0]) =>
    // Not stored: the page stays as it was.
    outbox.enqueue(writes).catch((error: unknown) => console.warn('web outbox:', error));
  const toggle = (set: LoggedSet) => void write([{ id: set.id, kind: 'set', patch: {}, hidden: !set.hidden }]);

  const select = (setId: string) => {
    if (setId === mark) return;
    ask(() => {
      setHeld(NONE);
      if (mark === null) openMark(setId);
      else replaceMark(setId);
    });
  };

  const change = (next: SetNumbers) => open && setHeld({ setId: open.id, draft: next, saving: held.saving });

  const save = () => {
    if (!open || !draft || held.saving) return;
    const writes = correction(open, draft.weightG, draft.reps);
    const from = open.id;
    const to = writes[1]!.id;
    setHeld({ ...held, saving: true });
    outbox.enqueue(writes).then(
      () => {
        // What was changed while SAVE was out is still unsaved, now of the new set.
        setHeld((h) => {
          if (h.setId !== from) return h;
          return h.draft === draft ? NONE : { setId: to, draft: h.draft, saving: false };
        });
        // Not if the editor was closed, or the page left, meanwhile.
        if (currentMark() === from) replaceMark(to);
      },
      (error: unknown) => {
        console.warn('web outbox:', error);
        setHeld((h) => ({ ...h, saving: false }));
      },
    );
  };

  const group = open && groups.find((each) => each.sets.some((set) => set.exerciseId === open.exerciseId));
  const name = group?.exercise?.name ?? words.unknownExercise;
  const editor = open && {
    name,
    set: open,
    exercise: group?.exercise,
    number: group?.numberOf.get(open.id) ?? open.setNo,
    draft: draft ?? { weightG: open.weightG, reps: open.reps },
    onChange: change,
    dirty,
    saving: held.saving,
    hidden: open.hidden,
    onSave: save,
  };
  const subview = !wide && editor !== undefined;

  const here = hrefOf({ name: 'session_detail', id });
  const back = subview ? { label: head.title, href: here } : { label: copy.stats.title, href: STATS };
  // The sub-view's back link points at this very page, so the app goes nowhere: it closes the sub-view.
  const closeSubview = (event: MouseEvent) => {
    const link = (event.target as Element).closest('a');
    if (subview && event.defaultPrevented && link?.getAttribute('href') === here) ask(discard);
  };

  const hideSession = (
    <SbButton
      label={head.hidden ? words.unhideSession : words.hideSession}
      ariaLabel={head.hidden ? copy.stats.unhideSession(head.date) : copy.stats.hideSession(head.date)}
      onClick={() => void write([{ id: session.id, kind: 'session', patch: {}, hidden: !head.hidden }])}
    />
  );

  const info = (label: string, value: string) => (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbText variant="body" className="tabular-nums">
        {value}
      </SbText>
    </SbBox>
  );
  const list = (
    <SbBox direction="column" gap="lg" className={wide ? 'min-w-0 max-w-[48rem]' : 'min-w-0'}>
      {groups.map((each) => (
        <SetList
          key={each.sets[0]!.exerciseId}
          group={each}
          selectedId={open?.id}
          phone={!wide}
          onSelect={select}
          onToggle={toggle}
        />
      ))}
    </SbBox>
  );

  return (
    <SbPage
      onClick={closeSubview}
      title={subview ? name : head.title}
      back={back}
      breadcrumb={back}
      titlePlacement={subview ? undefined : 'body'}
      actions={wide ? hideSession : undefined}
    >
      <SbBox ref={root} direction="column" gap="lg">
        {subview ? (
          <SetEditorView key={editor.set.id} {...editor} />
        ) : (
          <>
            <SbBox direction="column" gap="md" align="start">
              <SbBox direction="row" gap="lg" wrap>
                {info(words.routine, head.routine)}
                {info(words.started, session.startedAtMs === null ? copy.stats.noValue : formatTime(session.startedAtMs))}
                {info(words.sets, String(groups.flatMap((each) => each.sets).filter((set) => !set.hidden).length))}
                {head.hidden && <SbBadge label={copy.stats.hidden} />}
              </SbBox>
              {!wide && hideSession}
            </SbBox>
            {wide ? (
              // Measured whatever it holds: the column's own width.
              <div ref={splitRef} data-split>
                {sideBySide && editor ? (
                  <div className="grid grid-cols-[minmax(26rem,1fr)_minmax(20rem,28rem)] items-start gap-sb-xl">
                    {list}
                    <div className="sticky top-[var(--sb-page-header-size,0px)]">
                      <SetEditorCard {...editor} />
                    </div>
                  </div>
                ) : (
                  list
                )}
              </div>
            ) : (
              list
            )}
          </>
        )}
      </SbBox>
      <SbLayer
        open={panel && editor !== undefined}
        side="end"
        title={name}
        // The leave guard asks first if there are unsaved changes.
        onClose={() => ask(discard)}
        footer={editor && <SetSave {...editor} />}
      >
        {editor && (
          <>
            <SbText variant="label" tone="accent">
              {copy.session.setExtra(editor.number)}
            </SbText>
            <SetFields {...editor} />
          </>
        )}
      </SbLayer>
      {leaveConfirm}
    </SbPage>
  );
}

interface ListProps {
  group: SetGroup;
  selectedId: string | undefined;
  phone: boolean;
  onSelect: (setId: string) => void;
  onToggle: (set: LoggedSet) => void;
}

/**
 * One exercise's sets: each row opens its editor (a hidden one does not), with HIDE or UNHIDE after it in a column of
 * its own, its words ending at the list's edge and apart from the phone's chevron.
 */
function SetList({ group, selectedId, phone, onSelect, onToggle }: ListProps) {
  const name = group.exercise?.name ?? words.unknownExercise;
  return (
    <SbBox as="section" aria-label={name} direction="column">
      <SbBox direction="row" gap="xs" align="center" className="mb-sb-2xs">
        <SbHeading level={2} variant="title" className="min-w-0 wrap-anywhere">
          {name}
        </SbHeading>
        {group.tag && (
          <SbText variant="label" tone="description">
            {group.tag}
          </SbText>
        )}
      </SbBox>
      <ul>
        {group.sets.map((set) => {
          const number = group.numberOf.get(set.id) ?? set.setNo;
          const value = setDetail(group.exercise, set);
          const selected = set.id === selectedId;
          const mark = selected ? 'border-sb-accent' : 'border-transparent';
          // The selected row's fade spans the whole row, its HIDE column too (walk F20); its set button keeps the
          // state layer (the focus ring) but draws no hover tint or line of its own, which would stop at HIDE.
          const fade = selected && !phone ? 'bg-(image:--sb-gradient-accent-fade)' : '';
          return (
            <li key={set.id} data-selected={selected || undefined} className={`flex items-stretch border-t border-sb-outline ${fade}`}>
              <button
                type="button"
                data-row={set.id}
                aria-label={
                  set.hidden ? words.hiddenSet(number, name, value) : words.correct(number, name, value)
                }
                aria-current={selected || undefined}
                aria-disabled={set.hidden || undefined}
                onClick={() => !set.hidden && onSelect(set.id)}
                className={`flex min-h-14 min-w-0 grow items-center gap-sb-sm text-start ${phone ? 'pe-sb-md' : 'border-s-2 ps-sb-sm'} ${phone ? '' : `pe-sb-xs ${mark}`} ${set.hidden ? 'text-sb-description' : selected && !phone ? 'sb-state-layer hover:before:bg-transparent' : 'sb-state-layer sb-state-line'}`}
              >
                <SbText variant="label" tone="inherit" className="w-16 flex-none">
                  {copy.session.setExtra(number)}
                </SbText>
                <SbText variant="body" tone="inherit" className="min-w-0 grow tabular-nums">
                  {value}
                </SbText>
                {set.hidden && <SbBadge label={copy.stats.hidden} />}
                {phone && !set.hidden && <SbIcon name="forward" size="sm" className="text-sb-description" />}
              </button>
              <SbButton
                variant="ghost"
                label={set.hidden ? copy.stats.unhide : copy.stats.hide}
                ariaLabel={set.hidden ? words.unhideSet(number, name) : words.hideSet(number, name)}
                onClick={() => onToggle(set)}
                className="min-h-14 min-w-20 flex-none justify-end pe-0"
              />
            </li>
          );
        })}
      </ul>
    </SbBox>
  );
}
