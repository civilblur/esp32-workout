/**
 * HOME ASSISTANT's login (`WebSettings.dc.html`, the `ha` states): who the server is logged in as with LOG OUT, the env
 * login's line or why it was refused, or the LOG IN form and its TWO-FACTOR CODE step. Which login is in use is said:
 * LOGIN says the env login ("Server settings", with SWITCH USER, which opens the form under it; refused for a reason the
 * server's settings must fix, the form is open at once) or a web login over it ("Web app"; its LOG OUT goes back to the
 * env login). These act at once; they are not edits under SAVE. The password lives only in its field until
 * LOG IN sends it.
 */
import { useState, type FormEvent } from 'react';

import { SbBox, SbButton, SbConfirm, SbField, SbText, useSbWidth } from '../../../ds';
import type { HaStatusReply } from '../../../api/types';
import { useHaApi, useNow } from '../../context';
import { copy } from '../../copy';
import { formatTime } from '../../dates';
import { OfflineNotice, useServerBack, useServerOffline, Warning } from '../../ServerBanner';
import { codeOf } from './failureText';
import { canRetry, codeLine, envRefusal, loginLine, type LoginLine } from './haText';
import type { HaStatusState } from '../../haStatus';

const words = copy.homeAssistant;

/** The detail of a refusal, as the server wrote it (Home Assistant's reason for `ha_refused`). */
const detailOf = (error: unknown) =>
  typeof error === 'object' && error !== null && 'detail' in error && typeof error.detail === 'string'
    ? error.detail
    : '';

/** A label over its value, as the mockup's STATUS, URL and USER NAME. */
function Readout({ label, value, tone, live }: { label: string; value: string; tone?: 'description' | 'warning'; live?: boolean }) {
  return (
    <SbBox direction="column" gap="2xs" className="min-w-0">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbText variant="title" tone={tone} className="wrap-anywhere" aria-live={live ? 'polite' : undefined}>
        {value}
      </SbText>
    </SbBox>
  );
}

function StatusReadout({ status }: { status: HaStatusReply['status'] }) {
  const tone = status === 'unreachable' ? 'warning' : status === 'logged_out' ? 'description' : undefined;
  return <Readout label={words.status} value={words.statuses[status]} tone={tone} live />;
}

export function HaLogin({ state }: { state: HaStatusState }) {
  const ha = useHaApi();
  const now = useNow();
  const phone = useSbWidth() === 'phone';
  const { reply } = state;
  const [step, setStep] = useState<'form' | 'code'>('form');
  /** The login form is open under the env login (SWITCH USER). */
  const [switching, setSwitching] = useState(false);
  const [url, setUrl] = useState('');
  /** URL was typed in; until then, over the env login, it shows the env login's (most often the same Home Assistant). */
  const [urlTyped, setUrlTyped] = useState(false);
  const [username, setUsername] = useState('');
  const [password, setPassword] = useState('');
  const [code, setCode] = useState('');
  const [line, setLine] = useState<LoginLine | null>(null);
  const [codeProblem, setCodeProblem] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [note, setNote] = useState<string | null>(null);
  const [asking, setAsking] = useState(false);
  const [logoutProblem, setLogoutProblem] = useState<string | null>(null);
  const [retrying, setRetrying] = useState(false);
  const [retryProblem, setRetryProblem] = useState<string | null>(null);
  // While the server is gone the page's banner says so once; back, the status is read again (UX review of wave A).
  const serverGone = useServerOffline();
  useServerBack(() => void state.reload());
  /** When the last TRY AGAIN ended: said under the button while Home Assistant is still away. */
  const [triedAt, setTriedAt] = useState<number | null>(null);
  // Said only while nothing changed since: connected, logged out or another env_error is another story (forgotten while
  // rendering). The connection task's own tries (unreachable → connecting → unreachable) are not a change.
  const away = reply?.status === 'connecting' || reply?.status === 'unreachable';
  const shownKey = `${away ? 'away' : reply?.status}|${reply?.env_error}`;
  const [triedKey, setTriedKey] = useState(shownKey);
  if (triedKey !== shownKey) {
    setTriedKey(shownKey);
    setTriedAt(null);
  }

  // The status never came: say so, with RETRY; nothing else can be shown.
  if (!reply) return state.failed && !serverGone ? <OfflineNotice onRetry={() => void state.reload()} /> : null;

  const formUrl = urlTyped || !reply.from_env ? url : (reply.url ?? '');

  /** The login is over (logged in, or refused in a way that ends it): read where it stands now. */
  const settled = async () => {
    setStep('form');
    setSwitching(false);
    setCode('');
    setCodeProblem(null);
    await state.reload();
  };

  const logIn = async (event: FormEvent) => {
    event.preventDefault();
    if (busy) return;
    setBusy(true);
    setLine(null);
    setNote(null);
    try {
      const { result } = await ha.login(formUrl.trim(), username, password);
      if (result === 'two_factor') {
        setStep('code');
        setCode('');
        setCodeProblem(null);
      } else await settled();
    } catch (error) {
      setLine(loginLine(codeOf(error), detailOf(error), formUrl));
    } finally {
      // Never kept once sent.
      setPassword('');
      setBusy(false);
    }
  };

  const verify = async (event: FormEvent) => {
    event.preventDefault();
    if (busy) return;
    setBusy(true);
    setCodeProblem(null);
    try {
      await ha.sendCode(code.trim());
      await settled();
    } catch (error) {
      const failed = codeOf(error);
      const again = codeLine(failed);
      if (again) setCodeProblem(again);
      else {
        // The login is over: back to the form, saying why.
        setStep('form');
        setLine(loginLine(failed, detailOf(error), formUrl));
      }
    } finally {
      setBusy(false);
    }
  };

  const logOut = async () => {
    setBusy(true);
    setLogoutProblem(null);
    try {
      await ha.logout();
      setAsking(false);
      await settled();
    } catch (error) {
      const failed = codeOf(error);
      if (failed === 'erase_failed' || failed === 'env_login') {
        setAsking(false);
        if (failed === 'erase_failed') setNote(words.eraseFailed);
        await settled();
      } else {
        // Said in the section, not behind the dialog where nobody sees it.
        setAsking(false);
        setLogoutProblem(copy.settings.failed);
      }
    } finally {
      setBusy(false);
    }
  };

  /** TRY AGAIN: the server tries now (its answer comes once that try ended), then the status is read again. */
  const retry = async () => {
    if (retrying) return;
    setRetrying(true);
    setRetryProblem(null);
    setTriedAt(null);
    try {
      await ha.retry();
      setTriedAt(now());
    } catch (error) {
      setRetryProblem(codeOf(error) === 'offline' ? copy.login.offline : copy.settings.failed);
    } finally {
      await state.reload();
      setRetrying(false);
    }
  };

  const loggedIn = reply.status !== 'logged_out';
  // A read after the last answer failed: what is shown may be old, so say so above it.
  const stale = state.failed && !serverGone && <OfflineNotice onRetry={() => void state.reload()} />;

  if (step === 'code') {
    return (
      <SbBox as="form" aria-label={words.codeForm} direction="column" gap="md" onSubmit={(e: FormEvent) => void verify(e)}>
        {stale}
        <StatusReadout status={reply.status} />
        {/* The input 12rem as the mockup; its line has the whole row. */}
        <SbField label={words.code} description={codeProblem ? undefined : words.codeHint} error={codeProblem ?? undefined}>
          <SbField.Input
            inputMode="numeric"
            autoComplete="one-time-code"
            autoFocus
            value={code}
            onValueChange={setCode}
            className="max-w-[12rem]"
          />
        </SbField>
        <SbBox direction="row" wrap gap="xs">
          <SbButton label={words.verify} variant="primary" type="submit" loading={busy} className="min-w-[10rem]" />
          <SbButton
            label={words.cancel}
            onClick={() => {
              setStep('form');
              setCodeProblem(null);
            }}
          />
        </SbBox>
      </SbBox>
    );
  }

  const urlLine = line?.at === 'url' ? line.text : undefined;
  const credLine = line?.at === 'login' ? line.text : undefined;
  /**
   * The LOG IN form: alone while logged out, or under the env login (`overEnv`), with CANCEL and what it does said
   * first when it was opened by SWITCH USER (`onCancel`).
   */
  const loginForm = (overEnv = false, onCancel?: () => void) => (
    <SbBox as="form" aria-label={words.loginForm} direction="column" gap="md" onSubmit={(e: FormEvent) => void logIn(e)}>
      {!overEnv && stale}
      {note && (
        <SbText variant="body" tone="description">
          {note}
        </SbText>
      )}
      {/* Opened by SWITCH USER, what it does is said; after a refusal the warning above says why it is open. */}
      {overEnv ? (
        onCancel && (
          <SbText variant="body" tone="description">
            {words.switchHint}
          </SbText>
        )
      ) : (
        <StatusReadout status={reply.status} />
      )}
      <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(12rem,1fr))] gap-x-sb-lg gap-y-sb-md">
        <SbField label={words.url} error={urlLine} className="col-span-full">
          <SbField.Input
            type="text"
            inputMode="url"
            autoComplete="url"
            placeholder={words.urlPlaceholder}
            readOnly={busy}
            value={formUrl}
            onValueChange={(typed) => {
              setUrl(typed);
              setUrlTyped(true);
            }}
          />
        </SbField>
        <SbField label={words.username}>
          <SbField.Input
            autoComplete="username"
            readOnly={busy}
            autoFocus={onCancel !== undefined}
            aria-invalid={credLine ? true : undefined}
            value={username}
            onValueChange={setUsername}
          />
        </SbField>
        <SbField label={words.password} error={credLine}>
          <SbField.Input
            type="password"
            autoComplete="current-password"
            readOnly={busy}
            value={password}
            onValueChange={setPassword}
          />
        </SbField>
      </SbBox>
      <SbBox direction="row" wrap gap="xs">
        {/* 10rem as the mockup, so LOGGING IN… keeps its place. */}
        <SbButton
          label={busy ? words.loggingIn : words.logIn}
          variant="primary"
          type="submit"
          disabled={busy}
          className="min-w-[10rem]"
        />
        {onCancel && <SbButton label={words.cancel} disabled={busy} onClick={onCancel} />}
      </SbBox>
    </SbBox>
  );

  if (reply.from_env || loggedIn) {
    const refusal = reply.env_error ? envRefusal(reply.env_error) : null;
    // The env login refused for a reason only the server's settings fix (no TRY AGAIN): logging in here is the way on.
    const formByRefusal = reply.from_env && reply.env_error !== null && !canRetry(reply);
    const formOpen = reply.from_env && (switching || formByRefusal);
    // Right of USER NAME, the account's one action: LOG OUT of a web login, or SWITCH USER over the env login.
    const accountButton = !reply.from_env ? (
      <SbBox className="ms-auto shrink-0">
        <SbButton
          label={words.logOut}
          aria-haspopup="dialog"
          onClick={() => {
            setLogoutProblem(null);
            setAsking(true);
          }}
        />
      </SbBox>
    ) : (
      !formOpen && (
        <SbBox className="ms-auto shrink-0">
          <SbButton
            label={words.switchUser}
            onClick={() => {
              setLine(null);
              setNote(null);
              setUrlTyped(false);
              setSwitching(true);
            }}
          />
        </SbBox>
      )
    );
    // Which login is in use, once the server's settings hold one.
    const inUse = reply.env_login && (
      <Readout label={words.login} value={reply.from_env ? words.logins.env : words.logins.web} />
    );
    const username = reply.username && <Readout label={words.username} value={reply.username} />;
    return (
      <SbBox direction="column" gap="sm">
        {stale}
        {phone ? (
          // One layout at 390 whatever the state: STATUS, URL (wrapped anywhere), then USER NAME with its button.
          <SbBox direction="column" gap="md">
            <StatusReadout status={reply.status} />
            {inUse}
            {reply.url && <Readout label={words.url} value={reply.url} />}
            {(username || accountButton) && (
              <SbBox direction="row" align="end" gap="md">
                {username}
                {accountButton}
              </SbBox>
            )}
          </SbBox>
        ) : (
          <SbBox direction="row" wrap align="end" gap="md" className="gap-x-sb-xl">
            <StatusReadout status={reply.status} />
            {inUse}
            {reply.url && <Readout label={words.url} value={reply.url} />}
            {/* USER NAME and its button wrap together, so the button never sits alone on a row. */}
            <SbBox direction="row" align="end" gap="md" className="grow gap-x-sb-xl">
              {username}
              {accountButton}
            </SbBox>
          </SbBox>
        )}
        {refusal && (
          <SbBox direction="column" gap="2xs">
            <Warning>{refusal.reason}</Warning>
            <SbText variant="body" tone="description">
              {refusal.fix}
            </SbText>
          </SbBox>
        )}
        {canRetry(reply) && !state.failed && (
          <SbBox direction="column" gap="2xs" className="items-start">
            {/* 10rem, so TRYING… keeps its place. */}
            <SbButton
              label={retrying ? words.trying : words.tryAgain}
              ariaLabel={retrying ? undefined : words.retryLabel}
              loading={retrying}
              onClick={() => void retry()}
              className="min-w-[10rem]"
            />
            {retryProblem && <Warning>{retryProblem}</Warning>}
            {!retrying && !retryProblem && triedAt !== null && (
              <SbText variant="body" tone="description" role="status" className="tabular-nums">
                {words.stillOff(formatTime(triedAt))}
              </SbText>
            )}
          </SbBox>
        )}
        {logoutProblem && <Warning>{logoutProblem}</Warning>}
        {formOpen && (
          <SbBox className="border-t border-sb-outline pt-sb-md">
            {loginForm(
              true,
              formByRefusal
                ? undefined
                : () => {
                    setSwitching(false);
                    setLine(null);
                    setPassword('');
                  },
            )}
          </SbBox>
        )}
        <SbConfirm
          open={asking}
          title={reply.env_login && !reply.env_login_blocked ? words.logOutToEnvTitle : words.logOutTitle}
          description={
            reply.env_login_blocked
              ? words.logOutBlockedBody
              : reply.env_login
                ? words.logOutToEnvBody(reply.env_username ?? '')
                : words.logOutBody
          }
          confirmLabel={words.logOut}
          busy={busy}
          onConfirm={() => void logOut()}
          onCancel={() => setAsking(false)}
        />
      </SbBox>
    );
  }

  return loginForm();
}
