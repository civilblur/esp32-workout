/** ACCOUNTS: who can log in, the own password, adding and removing a user (ruling W19). */
import { useCallback, useEffect, useRef, useState, type FormEvent, type ReactNode } from 'react';

import { SbBox, SbButton, SbCard, SbConfirm, SbField, SbLayer, SbText } from '../../../ds';
import { useApi } from '../../context';
import { copy } from '../../copy';
import { Warning } from '../../ServerBanner';
import { codeOf, failureText } from './failureText';
import { ListFailed, Row } from './parts';
import { useServerList } from './useServerList';

const words = copy.settings;
const youTag = ` ${words.you}`;

interface AccountsProps {
  username: string;
  /** A password change or a removed account removed MCP tokens on the server. */
  onTokensRemoved?: () => void;
}

export function AccountsSection({ username, onTokensRemoved }: AccountsProps) {
  const api = useApi();
  const read = useCallback(() => api.accounts(), [api]);
  const { items, failed, reload } = useServerList(read);
  const [form, setForm] = useState<'password' | 'user' | null>(null);
  const [changed, setChanged] = useState(false);
  const [asked, setAsked] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [problem, setProblem] = useState<string | null>(null);
  const sending = useRef(false);

  const openForm = (next: 'password' | 'user') => {
    setChanged(false);
    setForm(next);
  };
  const close = () => setForm(null);

  // The server refuses the own account, so there is no REMOVE on it. An account removed from another browser ends
  // that browser's session, and the next answer leads it to the login.
  const remove = async (name: string) => {
    if (sending.current) return;
    sending.current = true;
    setBusy(true);
    setProblem(null);
    try {
      await api.removeAccount(name);
      onTokensRemoved?.();
      await reload();
    } catch (error) {
      if (codeOf(error) === 'not_found') {
        // Gone already, unless the new list still has the name: then the request never reached it.
        const listed = await reload();
        if (!listed || listed.includes(name)) setProblem(words.failed);
      } else setProblem(failureText(codeOf(error)));
    }
    sending.current = false;
    setBusy(false);
    setAsked(null);
  };

  return (
    <SbCard title={words.accounts}>
      {problem && <Warning>{problem}</Warning>}
      {!items && failed && <ListFailed onRetry={() => void reload()} />}
      {items && (
        <SbBox as="ul" aria-label={words.accounts}>
          {items.map((name) =>
            name === username ? (
              <Row
                key={name}
                action={
                  <SbButton variant="ghost" label={words.changePassword} onClick={() => openForm('password')} />
                }
              >
                <SbText variant="title">
                  {name}
                  <SbText variant="body" tone="description">
                    {youTag}
                  </SbText>
                </SbText>
              </Row>
            ) : (
              <Row
                key={name}
                action={
                  <SbButton
                    variant="ghost"
                    label={words.remove}
                    ariaLabel={words.removeUser(name)}
                    onClick={() => setAsked(name)}
                  />
                }
              >
                <SbText variant="title">{name}</SbText>
              </Row>
            ),
          )}
        </SbBox>
      )}
      {/* Not a `status`: the page's SAVE has that one. */}
      <SbBox aria-live="polite">{changed && <SbText variant="body">{words.passwordChanged}</SbText>}</SbBox>
      <SbBox>
        <SbButton label={words.addUser} iconStart="plus" onClick={() => openForm('user')} />
      </SbBox>
      {form === 'password' && (
        <PasswordLayer
          onClose={close}
          onDone={() => {
            setChanged(true);
            onTokensRemoved?.();
            close();
          }}
        />
      )}
      {form === 'user' && (
        <UserLayer
          onClose={close}
          onDone={() => {
            void reload();
            close();
          }}
        />
      )}
      <SbConfirm
        open={asked !== null}
        title={words.removeUserTitle(asked ?? '')}
        description={words.removeUserBody}
        confirmLabel={words.remove}
        busy={busy}
        onConfirm={() => asked && void remove(asked)}
        onCancel={() => setAsked(null)}
      />
    </SbCard>
  );
}

/**
 * One try at a time. `send` gives the passwords and they are dropped whatever the answer; a refusal's code is kept for
 * the form to say.
 */
function useTry(send: () => Promise<void>, forget: () => void, onDone: () => void) {
  const [code, setCode] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const sending = useRef(false);

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    if (sending.current) return;
    sending.current = true;
    setBusy(true);
    setCode(null);
    try {
      await send();
      forget();
      onDone();
    } catch (error) {
      forget();
      setCode(codeOf(error));
    }
    sending.current = false;
    setBusy(false);
  };

  return { code, busy, submit };
}

interface FormLayerProps {
  title: string;
  submitLabel: string;
  busy: boolean;
  /** About the whole try, not one field. */
  problem: string | null;
  onSubmit: (event: FormEvent) => void;
  onClose: () => void;
  children: ReactNode;
}

function FormLayer({ title, submitLabel, busy, problem, onSubmit, onClose, children }: FormLayerProps) {
  return (
    // Not closed while the answer is out: it would be lost.
    <SbLayer open title={title} onClose={() => !busy && onClose()}>
      {/* `post`: should the handler ever be missing, nothing typed goes into the address. */}
      <SbBox as="form" method="post" direction="column" gap="md" onSubmit={onSubmit} noValidate>
        {children}
        {problem && <Warning>{problem}</Warning>}
        <SbBox>
          <SbButton type="submit" variant="primary" label={submitLabel} loading={busy} />
        </SbBox>
      </SbBox>
    </SbLayer>
  );
}

interface LayerProps {
  onClose: () => void;
  onDone: () => void;
}

/** The field a refusal is about takes the focus, so it can be typed again at once. */
function useFocusOn(code: string | null, codes: string[]) {
  const ref = useRef<HTMLInputElement>(null);
  const wrong = code !== null && codes.includes(code);
  useEffect(() => {
    if (wrong) ref.current?.focus();
  }, [wrong]);
  return ref;
}

function PasswordLayer({ onClose, onDone }: LayerProps) {
  const api = useApi();
  const [current, setCurrent] = useState('');
  const [next, setNext] = useState('');
  const { code, busy, submit } = useTry(
    () => api.changePassword({ current_password: current, new_password: next }),
    () => {
      setCurrent('');
      setNext('');
    },
    onDone,
  );
  const currentInput = useFocusOn(code, ['bad_login']);
  const nextInput = useFocusOn(code, ['bad_password']);
  const fieldless = code !== null && code !== 'bad_login' && code !== 'bad_password';

  return (
    <FormLayer
      title={words.changePassword}
      submitLabel={words.savePassword}
      busy={busy}
      problem={fieldless ? failureText(code) : null}
      onSubmit={submit}
      onClose={onClose}
    >
      <SbField label={words.currentPassword} error={code === 'bad_login' ? words.wrongPassword : undefined}>
        <SbField.Input
          ref={currentInput}
          type="password"
          name="current-password"
          autoComplete="current-password"
          value={current}
          onValueChange={setCurrent}
        />
      </SbField>
      <SbField label={words.newPassword} error={code === 'bad_password' ? copy.login.badPassword : undefined}>
        <SbField.Input
          ref={nextInput}
          type="password"
          name="new-password"
          autoComplete="new-password"
          value={next}
          onValueChange={setNext}
        />
      </SbField>
      <SbText variant="body" tone="description">
        {words.passwordEnds}
      </SbText>
    </FormLayer>
  );
}

const nameErrors: Record<string, string> = {
  username_taken: words.usernameTaken,
  bad_username: copy.login.badUsername,
};

function UserLayer({ onClose, onDone }: LayerProps) {
  const api = useApi();
  const [name, setName] = useState('');
  const [password, setPassword] = useState('');
  const { code, busy, submit } = useTry(
    () => api.createAccount({ username: name, password }),
    () => setPassword(''),
    onDone,
  );
  const nameInput = useFocusOn(code, Object.keys(nameErrors));
  const passwordInput = useFocusOn(code, ['bad_password']);
  const nameError = code === null ? undefined : nameErrors[code];
  const fieldless = code !== null && nameError === undefined && code !== 'bad_password';

  return (
    <FormLayer
      title={words.addUserTitle}
      submitLabel={words.createUser}
      busy={busy}
      problem={fieldless ? failureText(code) : null}
      onSubmit={submit}
      onClose={onClose}
    >
      <SbField label={copy.login.username} error={nameError}>
        <SbField.Input
          ref={nameInput}
          name="new-username"
          autoComplete="off"
          autoCapitalize="none"
          spellCheck={false}
          value={name}
          onValueChange={setName}
        />
      </SbField>
      <SbField label={copy.login.password} error={code === 'bad_password' ? copy.login.badPassword : undefined}>
        <SbField.Input
          ref={passwordInput}
          type="password"
          name="new-password"
          autoComplete="new-password"
          value={password}
          onValueChange={setPassword}
        />
      </SbField>
    </FormLayer>
  );
}
