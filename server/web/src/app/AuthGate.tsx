/** Who is using the app: the first account, the login, or the app itself. */
import { useCallback, useEffect, useRef, useState } from 'react';

import { ApiError, type ApiClient } from '../api/client';
import { SbBox, SbHeading } from '../ds';
import { isUnanswered, type Replica } from '../model/replica';
import { ReplicaProvider } from '../model/ReplicaProvider';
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

type Found = Exclude<AuthState, { step: 'checking' }>;

/** Where the server says this browser stands. Throws when it does not say. */
async function findSession(api: ApiClient): Promise<Found> {
  try {
    if ((await api.setupStatus()).needs_setup) return { step: 'setup' };
    return { step: 'in', username: (await api.me()).username };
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
  // Counts the sessions ended, so a load that was under way for one does not open the app.
  const ended = useRef(0);

  const enter = useCallback(
    async (username: string) => {
      const before = ended.current;
      await replica.restore();
      // A failed one opens the app too: the frame says so, and the next refresh or RETRY fills it.
      const pulled = replica.load(username).catch(() => {});
      // What the cache gave is shown at once, the pull still under way.
      if (!replica.loaded()) await pulled;
      if (ended.current !== before) return;
      setAlreadySetUp(false);
      setState({ step: 'in', username });
    },
    [replica],
  );

  const toLogin = useCallback(() => {
    ended.current += 1;
    // Nothing of the session that ended stays in the tab.
    void replica.clear();
    setState({ step: 'login' });
  }, [replica]);

  useEffect(() => onSessionLost(toLogin), [onSessionLost, toLogin]);

  /** Opens the app on the cached replica, when there is one; the refresh says the server is away, or ends this. */
  const enterOffline = useCallback(
    async (live: () => boolean) => {
      const username = await replica.restore();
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
    findSession(api).then(
      (found) => {
        if (!live) return;
        if (found.step === 'in') void enter(found.username);
        else if (found.step === 'login') toLogin();
        else setState(found);
      },
      (error: unknown) => {
        if (!live) return;
        if (isUnanswered(error)) void enterOffline(() => live);
        else setUnreached(true);
      },
    );
    return () => {
      live = false;
    };
  }, [api, attempt, enter, enterOffline, toLogin]);

  const logOut = useCallback(async () => {
    try {
      await api.logout();
    } catch {
      // The session still stands. The refresh puts up the banner that says why.
      await replica.refresh().catch(() => {});
      return;
    }
    redirect('/');
    toLogin();
  }, [api, replica, toLogin]);

  if (state.step === 'in') {
    return (
      <ReplicaProvider replica={replica}>
        <AppFrame username={state.username} onLogOut={() => void logOut()} />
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
      notice={alreadySetUp ? copy.login.alreadySetUp : undefined}
      onSignedIn={enter}
      onAlreadySetUp={() => {
        setAlreadySetUp(true);
        toLogin();
      }}
    />
  );
}
