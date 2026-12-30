/**
 * NEW TOKEN (`WebSettings.dc.html`, the mcp tweak's new, bad name, too many, made and copied): a name, then the token
 * shown once: the ready Claude Code command first, then the token and the address for any other assistant. The token
 * lives in this component's state only: closing the layer drops it, and the server keeps only its hash, so once it is
 * shown only DONE closes at once; ×, Escape, back or a press outside ask first.
 */
import { useEffect, useRef, useState, type FormEvent } from 'react';

import { SbBox, SbButton, SbConfirm, SbField, SbLayer, SbText } from '../../../ds';
import type { NewMcpToken } from '../../../api/types';
import { useApi } from '../../context';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { codeOf, failureText } from './failureText';

const words = copy.mcpTokens;

/** How long a COPY button says COPIED. */
const COPIED_MS = 2000;

/** The MCP endpoint of the server this page came from (`protocol/README.md` "MCP endpoint"). */
const endpoint = () => `${window.location.origin}/mcp`;

/** The command `server/README.md` "Connecting an assistant" gives, filled in. */
const claudeCommand = (token: string) =>
  `claude mcp add --transport http workout ${endpoint()} --header "Authorization: Bearer ${token}"`;

/** The refusals the NAME field answers, and the field takes the focus for. */
const NAME_CODES = ['bad_name', 'name_taken'];

type Copied = 'token' | 'command' | 'address';

/** A touch screen (its main pointer coarse): no keyboard shortcut to copy with. */
const isTouch = () => typeof window.matchMedia === 'function' && window.matchMedia('(pointer: coarse)').matches;

interface LayerProps {
  onClose: () => void;
  /** A token was made, or refused past the cap: the list behind is out of date. */
  onChanged: () => void;
}

export function McpTokenLayer({ onClose, onChanged }: LayerProps) {
  const api = useApi();
  const [name, setName] = useState('');
  const [code, setCode] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [made, setMade] = useState<NewMcpToken | null>(null);
  const [askClose, setAskClose] = useState(false);
  const sending = useRef(false);
  const nameInput = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (code !== null && NAME_CODES.includes(code)) nameInput.current?.focus();
  }, [code]);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    if (sending.current) return;
    sending.current = true;
    setBusy(true);
    setCode(null);
    try {
      setMade(await api.createMcpToken(name.trim()));
      onChanged();
    } catch (error) {
      const refused = codeOf(error);
      setCode(refused);
      if (refused === 'too_many_tokens') onChanged();
    }
    sending.current = false;
    setBusy(false);
  };

  const nameError =
    code === 'bad_name'
      ? name.trim() === ''
        ? words.badName
        : words.badNameText
      : code === 'name_taken'
        ? words.nameTaken
        : undefined;
  const otherProblem = code !== null && !NAME_CODES.includes(code);

  // Not closed while the answer is out: the token would be made and never shown.
  const close = () => {
    if (busy) return;
    if (made) setAskClose(true);
    else onClose();
  };

  return (
    <SbLayer open title={words.newToken} onClose={close}>
      {made ? (
        <Made token={made} onDone={onClose} />
      ) : (
        <SbBox as="form" method="post" direction="column" gap="md" onSubmit={(e) => void submit(e)} noValidate>
          <SbField label={words.name} description={nameError ? undefined : words.nameHint} error={nameError}>
            <SbField.Input
              ref={nameInput}
              name="token-name"
              autoComplete="off"
              maxLength={64}
              value={name}
              onValueChange={setName}
            />
          </SbField>
          {otherProblem && <Warning>{code === 'too_many_tokens' ? words.full : failureText(code)}</Warning>}
          <SbBox>
            <SbButton type="submit" variant="primary" label={words.makeToken} loading={busy} />
          </SbBox>
        </SbBox>
      )}
      <SbConfirm
        open={askClose}
        title={words.closeTitle}
        description={words.closeBody}
        confirmLabel={words.close}
        onConfirm={onClose}
        onCancel={() => setAskClose(false)}
      />
    </SbLayer>
  );
}

function Made({ token, onDone }: { token: NewMcpToken; onDone: () => void }) {
  const [copied, setCopied] = useState<Copied | null>(null);
  const [byHand, setByHand] = useState<Copied | null>(null);
  const texts = useRef<Partial<Record<Copied, HTMLElement | null>>>({});
  // Known before the tap: plain HTTP on the home network gives a page no clipboard.
  const canCopy = typeof navigator.clipboard?.writeText === 'function';

  useEffect(() => {
    if (copied === null) return;
    const back = setTimeout(() => setCopied(null), COPIED_MS);
    return () => clearTimeout(back);
  }, [copied]);

  // Plain HTTP on the home network has no clipboard for a page: the text is selected instead, to copy by hand.
  const copyOut = async (what: Copied, text: string) => {
    try {
      if (!navigator.clipboard) throw new Error('no clipboard');
      await navigator.clipboard.writeText(text);
      setByHand(null);
      setCopied(what);
    } catch {
      const shown = texts.current[what];
      if (shown) window.getSelection()?.selectAllChildren(shown);
      setCopied(null);
      setByHand(what);
    }
  };

  /** `anywhere`: the token, one long word; else the line breaks at its spaces first. */
  const block = (what: Copied, text: string, tone: 'accent' | 'default', breaks: 'anywhere' | 'spaces') => (
    <SbText
      as="p"
      variant="body"
      tone={tone}
      ref={(el) => {
        texts.current[what] = el;
      }}
      className={`m-0 border border-sb-outline p-sb-sm tabular-nums ${breaks === 'anywhere' ? 'break-all' : '[overflow-wrap:anywhere]'}`}
    >
      {text}
    </SbText>
  );
  const part = (what: Copied, label: string, text: string, button: string, primary = false, note?: string) => (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      {block(what, text, what === 'token' ? 'accent' : 'default', what === 'token' ? 'anywhere' : 'spaces')}
      {note && (
        <SbText variant="body" tone="description">
          {note}
        </SbText>
      )}
      {byHand === what && (
        <SbText variant="body" aria-live="polite">
          {isTouch() ? words.copyByHandTouch : words.copyByHand}
        </SbText>
      )}
      <SbBox>
        <SbButton
          variant={primary ? 'primary' : undefined}
          label={copied === what ? words.copied : button}
          onClick={() => void copyOut(what, text)}
        />
      </SbBox>
    </SbBox>
  );

  return (
    <SbBox direction="column" gap="md">
      <SbText variant="body">{words.shownOnce}</SbText>
      {part(
        'command',
        words.addToClaude,
        claudeCommand(token.token),
        canCopy ? words.copyCommand : words.selectCommand,
        true,
        words.commandHolds,
      )}
      <SbBox direction="column" gap="md" className="border-t border-sb-outline pt-sb-md">
        <SbText variant="body" tone="description">
          {words.otherAssistant}
        </SbText>
        {part('token', words.token, token.token, canCopy ? words.copyToken : words.selectToken)}
        {part('address', words.address, endpoint(), canCopy ? words.copyAddress : words.selectAddress)}
      </SbBox>
      <SbBox justify="end" className="border-t border-sb-outline pt-sb-md">
        <SbButton label={words.done} onClick={onDone} />
      </SbBox>
    </SbBox>
  );
}
