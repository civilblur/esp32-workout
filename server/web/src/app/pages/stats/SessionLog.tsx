/** The range's sessions, newest first; HIDE takes one out of every count, UNHIDE brings it back (W31). */
import { useState } from 'react';

import { SbBadge, SbBox, SbButton, SbCard, SbTable, SbText, useSbWidth, type SbTableColumn } from '../../../ds';
import { useOutbox, useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { hrefOf, openInApp } from '../../router';
import { sessionLog, type SessionRow } from './statsModel';

const words = copy.stats;
const PAGE = 10;

/** A hidden row's text is dim. */
function Cell({ row, text }: { row: SessionRow; text: string }) {
  return (
    <SbText variant="body" tone={row.hidden ? 'description' : 'default'} className="tabular-nums">
      {text}
    </SbText>
  );
}

/** The date opens the session's own page. */
function DateLink({ row, phone }: { row: SessionRow; phone: boolean }) {
  const href = hrefOf({ name: 'session_detail', id: row.sessionId });
  return (
    <a
      href={href}
      onClick={(event) => openInApp(href, event)}
      className="sb-state-layer sb-state-line inline-flex min-h-11 items-center underline underline-offset-4"
    >
      <SbText variant={phone ? 'title' : 'body'} tone={row.hidden ? 'description' : 'default'}>
        {row.date}
      </SbText>
    </a>
  );
}

function columns(phone: boolean): SbTableColumn<SessionRow>[] {
  const date: SbTableColumn<SessionRow> = {
    key: 'date',
    header: words.date,
    primary: true,
    render: (row) => (
      <SbBox as="span" direction="row" gap="sm" align="baseline" wrap={phone}>
        <DateLink row={row} phone={phone} />
        {phone && (
          <SbText variant="body" tone="description">
            {words.routineVariant(row.routine, row.variant)}
          </SbText>
        )}
        {!phone && row.hidden && <SbBadge label={words.hidden} />}
      </SbBox>
    ),
  };
  const routine: SbTableColumn<SessionRow>[] = [
    { key: 'routine', header: words.routine, render: (row) => <Cell row={row} text={row.routine} /> },
    { key: 'variant', header: words.variant, render: (row) => <Cell row={row} text={row.variant || words.noValue} /> },
  ];
  return [
    date,
    // On a phone the routine stands beside the date (the mockup).
    ...(phone ? [] : routine),
    { key: 'sets', header: words.sets, align: 'end', render: (row) => <Cell row={row} text={String(row.sets)} /> },
    {
      key: 'duration',
      header: words.duration,
      align: 'end',
      render: (row) => (
        <SbBox as="span" direction="row" gap="sm" align="baseline">
          <Cell row={row} text={row.duration} />
          {/* On a phone the badge follows the numbers (the mockup). */}
          {phone && row.hidden && <SbBadge label={words.hidden} />}
        </SbBox>
      ),
    },
  ];
}

export function SessionLog({ first, last }: { first: string; last: string }) {
  const phone = useSbWidth() === 'phone';
  const outbox = useOutbox();
  const snapshot = useSnapshot();
  const [count, setCount] = useState(PAGE);
  const log = sessionLog(snapshot, first, last);

  /** Through the web outbox (WS5): shown at once, sent when the server can be reached. */
  const toggle = (row: SessionRow) =>
    outbox
      .enqueue([{ id: row.sessionId, kind: 'session', patch: {}, hidden: !row.hidden }])
      // Not stored: the row stays as it was.
      .catch((error: unknown) => console.warn('web outbox:', error));

  return (
    <SbCard title={words.sessionsLog}>
      <SbTable
        caption={words.sessionsLog}
        columns={columns(phone)}
        rows={log.slice(0, count)}
        rowKey={(row) => row.sessionId}
        action={{
          header: words.action,
          render: (row) => (
            <SbButton
              label={row.hidden ? words.unhide : words.hide}
              ariaLabel={row.hidden ? words.unhideSession(row.date) : words.hideSession(row.date)}
              variant={phone ? 'secondary' : 'ghost'}
              onClick={() => void toggle(row)}
            />
          ),
        }}
      />
      {log.length > count && <SbButton label={words.showMore} onClick={() => setCount(count + PAGE)} />}
    </SbCard>
  );
}
