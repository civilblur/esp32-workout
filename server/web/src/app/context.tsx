/** What pages read besides the snapshot; tests pass fakes. */
import { createContext, useContext, useMemo, type ReactNode } from 'react';

import type { ApiClient } from '../api/client';
import { silentHaApi, type HaApi } from '../api/ha';

interface AppServices {
  api: ApiClient;
  /** The server's own Home Assistant login (`api/ha.ts`). */
  ha: HaApi;
  now: () => number;
}

const Context = createContext<AppServices | null>(null);

export function AppServicesProvider({
  api,
  ha = silentHaApi,
  now = Date.now,
  children,
}: {
  api: ApiClient;
  /** Without one (a page test that doesn't look at HOME ASSISTANT), nothing ever answers. */
  ha?: HaApi;
  now?: () => number;
  children: ReactNode;
}) {
  const services = useMemo(() => ({ api, ha, now }), [api, ha, now]);
  return <Context value={services}>{children}</Context>;
}

function useServices(): AppServices {
  const services = useContext(Context);
  if (services === null) throw new Error('no AppServicesProvider above');
  return services;
}

export const useApi = (): ApiClient => useServices().api;
export const useHaApi = (): HaApi => useServices().ha;
export const useNow = (): (() => number) => useServices().now;
