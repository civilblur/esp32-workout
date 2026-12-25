/** What pages read besides the snapshot; tests pass fakes. */
import { createContext, useContext, useMemo, type ReactNode } from 'react';

import type { ApiClient } from '../api/client';

interface AppServices {
  api: ApiClient;
  now: () => number;
}

const Context = createContext<AppServices | null>(null);

export function AppServicesProvider({
  api,
  now = Date.now,
  children,
}: {
  api: ApiClient;
  now?: () => number;
  children: ReactNode;
}) {
  const services = useMemo(() => ({ api, now }), [api, now]);
  return <Context value={services}>{children}</Context>;
}

function useServices(): AppServices {
  const services = useContext(Context);
  if (services === null) throw new Error('no AppServicesProvider above');
  return services;
}

export const useApi = (): ApiClient => useServices().api;
export const useNow = (): (() => number) => useServices().now;
