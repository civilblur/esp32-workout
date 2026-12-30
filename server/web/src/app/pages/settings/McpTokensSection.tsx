/**
 * MCP TOKENS (`WebSettings.dc.html`, the mcp tweak; GLOSSARY "MCP token"): the tokens an AI assistant sends to the
 * server's MCP endpoint, who made each and when it was last used, removing one and making another.
 */
import { useCallback, useRef, useState } from 'react';

import { SbBox, SbButton, SbCard, SbConfirm, SbText } from '../../../ds';
import type { McpTokenRow } from '../../../api/types';
import { localDay } from '../../../model/days';
import { useApi, useNow } from '../../context';
import { copy } from '../../copy';
import { formatDayMonth, formatTime } from '../../dates';
import { Warning } from '../../ServerBanner';
import { codeOf, failureText } from './failureText';
import { McpTokenLayer } from './McpTokenLayer';
import { ListFailed, Row } from './parts';
import { useServerList } from './useServerList';

const words = copy.mcpTokens;

/** The server's cap on live tokens (`slices/mcp_access` `MAX_TOKENS`). */
export const MAX_MCP_TOKENS = 20;

/** The day a token was made: with its year when that is not this year's (tokens live for years). */
const madeDay = (ms: number, nowMs: number) => {
  const day = localDay(ms);
  const year = day.slice(0, 4);
  return year === localDay(nowMs).slice(0, 4) ? formatDayMonth(day) : `${formatDayMonth(day)} ${year}`;
};

/** Today a clock time, else the day, as the devices' "Synced". */
const when = (ms: number, nowMs: number) => {
  const day = localDay(ms);
  return day === localDay(nowMs) ? formatTime(ms) : formatDayMonth(day);
};

export function McpTokensSection({ username }: { username: string }) {
  const api = useApi();
  const now = useNow();
  const read = useCallback(() => api.mcpTokens(), [api]);
  const { items, failed, reload } = useServerList(read);
  const [making, setMaking] = useState(false);
  const [asked, setAsked] = useState<McpTokenRow | null>(null);
  const [busy, setBusy] = useState(false);
  const [problem, setProblem] = useState<string | null>(null);
  const sending = useRef(false);

  const remove = async (token: McpTokenRow) => {
    if (sending.current) return;
    sending.current = true;
    setBusy(true);
    setProblem(null);
    try {
      await api.removeMcpToken(token.id);
      await reload();
    } catch (error) {
      // Gone already: the new list says so.
      if (codeOf(error) === 'not_found') await reload();
      else setProblem(failureText(codeOf(error)));
    }
    sending.current = false;
    setBusy(false);
    setAsked(null);
  };

  const full = items !== null && items.length >= MAX_MCP_TOKENS;

  return (
    <SbCard title={words.title}>
      <SbText variant="body" tone="description">
        {words.intro}
      </SbText>
      {problem && <Warning>{problem}</Warning>}
      {!items && failed && <ListFailed onRetry={() => void reload()} />}
      {items?.length === 0 && (
        <SbText variant="body" tone="description">
          {words.none}
        </SbText>
      )}
      {items && items.length > 0 && (
        <SbBox as="ul" aria-label={words.title}>
          {items.map((token) => (
            <Row
              key={token.id}
              action={
                <SbButton
                  variant="ghost"
                  label={words.remove}
                  ariaLabel={words.removeToken(token.name)}
                  onClick={() => setAsked(token)}
                />
              }
            >
              <SbBox direction="column" className="py-sb-xs">
                <SbText variant="title">{token.name}</SbText>
                <SbText variant="body" tone="description" className="tabular-nums">
                  {words.made(
                    madeDay(token.created_at_ms, now()),
                    token.created_by === username ? words.you : token.created_by,
                  )}
                </SbText>
                <SbText variant="body" tone="description" className="tabular-nums">
                  {token.last_used_ms === null ? words.neverUsed : words.lastUsed(when(token.last_used_ms, now()))}
                </SbText>
              </SbBox>
            </Row>
          ))}
        </SbBox>
      )}
      {full && (
        <SbText variant="body" tone="description">
          {words.full}
        </SbText>
      )}
      <SbBox>
        <SbButton label={words.newToken} iconStart="plus" disabled={full} onClick={() => setMaking(true)} />
      </SbBox>
      {making && (
        <McpTokenLayer
          onClose={() => {
            setMaking(false);
            void reload();
          }}
          onRefused={() => void reload()}
        />
      )}
      <SbConfirm
        open={asked !== null}
        title={words.removeTitle(asked?.name ?? '')}
        description={words.removeBody}
        confirmLabel={words.remove}
        busy={busy}
        onConfirm={() => asked && void remove(asked)}
        onCancel={() => setAsked(null)}
      />
    </SbCard>
  );
}
