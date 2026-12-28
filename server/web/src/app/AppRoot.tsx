import { useState } from 'react';

import { createApiClient } from '../api/client';
import { createHaApi } from '../api/ha';
import type { LocalStore } from '../model/localStore';
import { Replica } from '../model/replica';
import { AuthGate } from './AuthGate';
import { AppServicesProvider } from './context';

/** One API client and one replica for the tab. */
function createServices(store: LocalStore) {
  const listeners = new Set<() => void>();
  const onUnauthorized = () => listeners.forEach((listener) => listener());
  const api = createApiClient({ onUnauthorized });
  const ha = createHaApi({ onUnauthorized });
  const onSessionLost = (listener: () => void) => {
    listeners.add(listener);
    return () => {
      listeners.delete(listener);
    };
  };
  return { api, ha, replica: new Replica(api, { store }), onSessionLost };
}

export function AppRoot({ store }: { store: LocalStore }) {
  const [{ api, ha, replica, onSessionLost }] = useState(() => createServices(store));
  return (
    <AppServicesProvider api={api} ha={ha}>
      <AuthGate replica={replica} onSessionLost={onSessionLost} />
    </AppServicesProvider>
  );
}
