/** Who is using the app: the first account, the login, or the app itself. */
import { useCallback, useEffect, useRef, useState } from 'react';

import { ApiError, type ApiClient } from '../api/client';
import type { SessionReply } from '../api/types';
import { SbBox, SbHeading } from '../ds';
import { isUnanswered, type Replica } from '../model/replica';
import { ReplicaProvider } from '../model/ReplicaProvider';
import { logoutPending } from '../model/sessionMarks';
import { AppFrame } from './AppFrame';
import { useApi } from './context';
import { copy } from './copy';
import { LoginPage } from './pages/LoginPage';
import { redirect } from './router';
import { OfflineNotice } from './ServerBanner';

export type AuthState = { step: 'checking' } | { step: 'setup' } | { step: 'login' } | { step: 'in'; username: string };

export interface AuthGateProps {
  replica: Replica;
  /** Calls the listener when the server no longer knows the session; returns the way to stop. */
  onSessionLost: (listener: () => void) => () => void;
}

type Found = { step: 'setup' } | { step: 'login' } | { step: 'in'; session: SessionReply };

/** Where the server says this browser stands. Throws when it does not say. */
async function findSession(api: ApiClient): Promise<Found> {
  try {
    if ((await api.setupStatus()).needs_setup) return { step: 'setup' };
    return { step: 'in', session: await api.me() };
  } catch (error) {
    if (error instanceof ApiError && error.status === 401) return { step: 'login' };
    throw error;
  }
}

export function AuthGate({ replica, onSessionLost }: AuthGateProps) {
  const api = useApi();
  const [state, setState] = useState<AuthState>({ step: 'checking' });
  const [unreached, setUnreached] = useState(false);
  const [attempt, setAttempt] = useState(0);
  // Says on the login why the first account's form went away.
  const [alreadySetUp, setAlreadySetUp] = useState(false);
  const [eraseFailed, setEraseFailed] = useState(false);
  // The pending logout under way, so it is not sent twice and a login can wait for it.
  const loggingOut = useRef<Promise<void> | null>(null);
  // Counts the sessions ended, so a load that was under way for one does not open the app.
  const ended = useRef(0);

  const enter = useCallback(
    async ({ username, expires_at_ms }: SessionReply) => {
      const before = ended.current;
      await replica.restore();
      // A failed one opens the app too: the frame says so, and the next refresh or RETRY fills it.
      const pulled = replica.load(username, expires_at_ms ?? null).catch(() => {});
      // What the cache gave is shown at once, the pull still under way.
      if (!replica.loaded()) await pulled;
      if (ended.current !== before) return;
      setAlreadySetUp(false);
      setState({ step: 'in', username });
    },
    [replica],
  );

  /** After the login or the first account's form. */
  const signedIn = useCallback(
    (session: SessionReply) => {
      // The login ended the session of the cookie it came with: nothing is left to log out.
      logoutPending.unset();
      return enter(session);
    },
    [enter],
  );

  const toLogin = useCallback(() => {
    ended.current += 1;
    // The line is about this erase, not an earlier one.
    setEraseFailed(false);
    // Nothing of the session that ended stays in the tab or in the browser.
    void replica.clear().then((erased) => setEraseFailed(!erased));
    setState({ step: 'login' });
  }, [replica]);

  useEffect(() => onSessionLost(toLogin), [onSessionLost, toLogin]);

  /** Sends the logout the server has not had, if there is one. It stays pending when the server does not take it. */
  const sendLogout = useCallback((): Promise<void> => {
    if (!logoutPending.isSet()) return Promise.resolve();
    loggingOut.current ??= api
      .logout()
      .then(
        () => logoutPending.unset(),
        () => {},
      )
      .finally(() => {
        loggingOut.current = null;
      });
    return loggingOut.current;
  }, [api]);

  /** Opens the app on the cached replica, when there is one; the refresh says the server is away, or ends this. */
  const enterOffline = useCallback(
    async (live: () => boolean) => {
      const username = await replica.restore({ offline: true });
      if (!live()) return;
      if (username === null) {
        setUnreached(true);
        return;
      }
      setState({ step: 'in', username });
      void replica.refresh().catch(() => {});
    },
    [replica],
  );

  useEffect(() => {
    let live = true;
    const start = async () => {
      // Before anything else. Until the server has it, the old cookie opens nothing.
      await sendLogout();
      if (!live) return;
      if (logoutPending.isSet()) return toLogin();
      try {
        const found = await findSession(api);
        if (!live) return;
        if (found.step === 'in' && logoutPending.isSet()) {
          // Asked for while the session was looked up: the cookie still works, and must not let anyone in.
          void sendLogout();
          toLogin();
        } else if (found.step === 'in') void enter(found.session);
        else if (found.step === 'login') toLogin();
        else setState(found);
      } catch (error) {
        if (!live) return;
        if (isUnanswered(error)) void enterOffline(() => live);
        else setUnreached(true);
      }
    };
    void start();
    return () => {
      live = false;
    };
  }, [api, attempt, enter, enterOffline, sendLogout, toLogin]);

  /** Here at once, whatever the server does; the server is told now, or when it next answers. */
  const logOut = useCallback(() => {
    logoutPending.set();
    redirect('/');
    toLogin();
    void sendLogout();
  }, [sendLogout, toLogin]);

  if (state.step === 'in') {
    return (
      <ReplicaProvider replica={replica}>
        <AppFrame username={state.username} onLogOut={logOut} />
      </ReplicaProvider>
    );
  }
  if (state.step === 'checking') {
    return (
      <SbBox as="main" direction="column" align="center" justify="center" gap="lg" p="xl" className="min-h-dvh">
        <SbHeading level={1}>{copy.brand}</SbHeading>
        {unreached && (
          <OfflineNotice
            onRetry={() => {
              setUnreached(false);
              setAttempt((n) => n + 1);
            }}
          />
        )}
      </SbBox>
    );
  }
  return (
    <LoginPage
      key={state.step}
      mode={state.step}
      notice={eraseFailed ? copy.login.eraseFailed : alreadySetUp ? copy.login.alreadySetUp : undefined}
      onBeforeSubmit={sendLogout}
      onSignedIn={signedIn}
      onAlreadySetUp={() => {
        setAlreadySetUp(true);
        toLogin();
      }}
    />
  );
}
