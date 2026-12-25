import { useState } from 'react';

import { createApiClient } from '../api/client';
import { Replica } from '../model/replica';
import { AuthGate } from './AuthGate';
import { AppServicesProvider } from './context';

/** One API client and one replica for the tab. */
function createServices() {
  const listeners = new Set<() => void>();
  const api = createApiClient({ onUnauthorized: () => listeners.forEach((listener) => listener()) });
  const onSessionLost = (listener: () => void) => {
    listeners.add(listener);
    return () => {
      listeners.delete(listener);
    };
  };
  return { api, replica: new Replica(api), onSessionLost };
}

export function AppRoot() {
  const [{ api, replica, onSessionLost }] = useState(createServices);
  return (
    <AppServicesProvider api={api}>
      <AuthGate replica={replica} onSessionLost={onSessionLost} />
    </AppServicesProvider>
  );
}
