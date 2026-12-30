/** Log in, or make the first account (WebLogin.dc.html). */
import { useEffect, useRef, useState, type FormEvent } from 'react';

import { ApiError } from '../../api/client';
import type { SessionReply } from '../../api/types';
import { SbBox, SbButton, SbCard, SbField, SbHeading, SbText, useSbWidth } from '../../ds';
import { useApi } from '../context';
import { copy } from '../copy';
import { Warning } from '../ServerBanner';

type FieldName = 'username' | 'password' | 'token';

const messages: Record<string, string> = {
  bad_login: copy.login.wrongLogin,
  rate_limited: copy.login.rateLimited,
  bad_setup_token: copy.login.wrongSetupToken,
  bad_username: copy.login.badUsername,
  bad_password: copy.login.badPassword,
  busy: copy.login.busy,
  offline: copy.login.offline,
};

/** The codes that say which field is wrong; the others are about the whole try. */
const fields: Record<string, FieldName> = {
  bad_login: 'password',
  bad_setup_token: 'token',
  bad_username: 'username',
  bad_password: 'password',
};

/**
 * The server's own checks of a new account (`slices/accounts/model.rs`, R24), done here first so every empty or wrong
 * field is said at once, before the setup token is checked (walk F19): each wrong field's message.
 */
export function checkNewAccount(
  username: string,
  password: string,
  token: string,
): Partial<Record<FieldName, string>> {
  const errors: Partial<Record<FieldName, string>> = {};
  const name = [...username.toLowerCase()];
  const possible =
    name.length <= 32 && name.every((ch) => /^[a-z0-9_.-]$/.test(ch)) && name.some((ch) => ch !== '.');
  if (name.length === 0) errors.username = copy.login.enterUsername;
  else if (!possible) errors.username = copy.login.badUsername;
  const length = [...password].length;
  if (length === 0) errors.password = copy.login.enterPassword;
  else if (length < 6 || length > 128) errors.password = copy.login.badPassword;
  if (token.trim() === '') errors.token = copy.login.enterSetupToken;
  return errors;
}

export interface LoginPageProps {
  mode: 'login' | 'setup';
  /** Why this form is shown, when that needs saying. */
  notice?: string;
  /** Waited for before the form is sent. */
  onBeforeSubmit?: () => Promise<void>;
  onSignedIn: (session: SessionReply) => void | Promise<void>;
  /** The first account was made meanwhile. */
  onAlreadySetUp: () => void;
}

export function LoginPage({ mode, notice, onBeforeSubmit, onSignedIn, onAlreadySetUp }: LoginPageProps) {
  const api = useApi();
  const phone = useSbWidth() === 'phone';
  const setup = mode === 'setup';
  const [username, setUsername] = useState('');
  const [password, setPassword] = useState('');
  const [token, setToken] = useState('');
  const [code, setCode] = useState<string | null>(null);
  /** FIRST ACCOUNT's own checks, by field, until that field is typed in again. */
  const [checks, setChecks] = useState<Partial<Record<FieldName, string>>>({});
  const [busy, setBusy] = useState(false);
  const sending = useRef(false);
  const usernameInput = useRef<HTMLInputElement>(null);
  const passwordInput = useRef<HTMLInputElement>(null);
  const tokenInput = useRef<HTMLInputElement>(null);

  // To the field that is wrong, so it can be typed again at once.
  useEffect(() => {
    const inputs = { username: usernameInput, password: passwordInput, token: tokenInput };
    const wrong = code === null ? undefined : fields[code];
    if (wrong) inputs[wrong].current?.focus();
  }, [code]);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    if (sending.current) return;
    const found = setup ? checkNewAccount(username, password, token) : {};
    const wrong = (['username', 'password', 'token'] as const).find((name) => found[name] !== undefined);
    if (wrong) {
      setChecks(found);
      setCode(null);
      ({ username: usernameInput, password: passwordInput, token: tokenInput })[wrong].current?.focus();
      return;
    }
    setChecks({});
    sending.current = true;
    setBusy(true);
    setCode(null);
    try {
      await onBeforeSubmit?.();
      const reply = setup
        ? await api.setup({ username, password, setup_token: token })
        : await api.login({ username, password });
      setPassword('');
      await onSignedIn(reply);
    } catch (error) {
      setPassword('');
      const failed = error instanceof ApiError ? error.code : 'unknown';
      if (failed === 'already_set_up') onAlreadySetUp();
      else setCode(failed);
    }
    sending.current = false;
    setBusy(false);
  };

  const field = code === null ? undefined : fields[code];
  const errorOf = (name: FieldName) => checks[name] ?? (field === name ? messages[code!] : undefined);
  const typed = (name: FieldName, set: (value: string) => void) => (value: string) => {
    set(value);
    if (checks[name] !== undefined) setChecks((now) => ({ ...now, [name]: undefined }));
  };
  const known = code !== null && code in messages;

  return (
    <SbBox
      as="main"
      direction="column"
      align="center"
      justify="center"
      px={phone ? 'md' : 'xl'}
      py="xl"
      className="min-h-dvh"
    >
      <SbBox width="full" className="max-w-[22rem]">
        <SbCard as="div">
          {/* With the card's own 16 px: 32 px around the form, 24 px on a phone. */}
          {/* `post`: should the handler ever be missing, nothing typed goes into the address. */}
          <SbBox
            as="form"
            method="post"
            direction="column"
            gap="md"
            p={phone ? 'xs' : 'md'}
            onSubmit={submit}
            noValidate
          >
            <SbBox direction="column" gap="2xs" pb="xs">
              <SbText variant="label" tone="description">
                {copy.brand}
              </SbText>
              <SbHeading level={1}>{setup ? copy.login.firstAccount : copy.login.title}</SbHeading>
            </SbBox>
            {notice && code === null && <Warning>{notice}</Warning>}
            <SbField
              label={copy.login.username}
              description={setup ? copy.login.usernameHelp : undefined}
              error={errorOf('username')}
            >
              <SbField.Input
                ref={usernameInput}
                name="username"
                autoComplete="username"
                autoCapitalize="none"
                spellCheck={false}
                value={username}
                onValueChange={typed('username', setUsername)}
              />
            </SbField>
            <SbField
              label={copy.login.password}
              description={setup ? copy.login.passwordHelp : undefined}
              error={errorOf('password')}
            >
              <SbField.Input
                ref={passwordInput}
                name="password"
                type="password"
                autoComplete={setup ? 'new-password' : 'current-password'}
                value={password}
                onValueChange={typed('password', setPassword)}
              />
            </SbField>
            {setup && (
              <SbField label={copy.login.setupToken} description={copy.login.setupTokenHint} error={errorOf('token')}>
                <SbField.Input
                  ref={tokenInput}
                  name="setup-token"
                  autoComplete="off"
                  autoCapitalize="none"
                  spellCheck={false}
                  value={token}
                  onValueChange={typed('token', setToken)}
                />
              </SbField>
            )}
            {code !== null && field === undefined && (
              <Warning code={known ? undefined : code}>{known ? messages[code] : copy.login.offline}</Warning>
            )}
            <SbBox direction="column" pt="xs">
              <SbButton
                type="submit"
                variant="primary"
                size="lg"
                width="full"
                loading={busy}
                label={setup ? copy.login.createAccount : copy.login.logIn}
              />
            </SbBox>
          </SbBox>
        </SbCard>
      </SbBox>
    </SbBox>
  );
}
