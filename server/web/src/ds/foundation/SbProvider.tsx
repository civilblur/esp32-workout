import { createContext, useContext, useLayoutEffect, useMemo, useSyncExternalStore, type ReactNode } from 'react';
import { sbMessagesEn, type SbMessages } from '../locales/en';
import type { SbTheme } from './types';

/** Some of the catalog's texts, by group, where a product words them differently. */
export type SbMessagesOverride = { [Group in keyof SbMessages]?: Partial<SbMessages[Group]> };

const LIGHT_QUERY = '(prefers-color-scheme: light)';

// Without a provider: the catalog, and dark as `tokens.css` draws `:root`.
const ThemeContext = createContext<SbTheme>('dark');
const MessagesContext = createContext<SbMessages>(sbMessagesEn);

function subscribePreference(onChange: () => void): () => void {
  const query = window.matchMedia(LIGHT_QUERY);
  query.addEventListener('change', onChange);
  return () => query.removeEventListener('change', onChange);
}

const preferredTheme = (): SbTheme => (window.matchMedia(LIGHT_QUERY).matches ? 'light' : 'dark');

function mergeMessages(override: SbMessagesOverride): SbMessages {
  return {
    layer: { ...sbMessagesEn.layer, ...override.layer },
    shell: { ...sbMessagesEn.shell, ...override.shell },
    confirm: { ...sbMessagesEn.confirm, ...override.confirm },
    select: { ...sbMessagesEn.select, ...override.select },
    table: { ...sbMessagesEn.table, ...override.table },
    chart: { ...sbMessagesEn.chart, ...override.chart },
  };
}

export interface SbProviderProps {
  /** `system` follows `prefers-color-scheme`, dark without a preference. @default 'system' */
  theme?: SbTheme | 'system';
  /** Overrides of the catalog's texts. */
  messages?: SbMessagesOverride;
  children: ReactNode;
}

/** The one root of the design system: it sets `data-theme` on `<html>` and hands down the words. */
export function SbProvider({ theme = 'system', messages, children }: SbProviderProps) {
  const preferred = useSyncExternalStore(subscribePreference, preferredTheme);
  const resolved = theme === 'system' ? preferred : theme;
  const merged = useMemo(() => (messages ? mergeMessages(messages) : sbMessagesEn), [messages]);

  useLayoutEffect(() => {
    document.documentElement.dataset.theme = resolved;
  }, [resolved]);

  return (
    <ThemeContext value={resolved}>
      <MessagesContext value={merged}>{children}</MessagesContext>
    </ThemeContext>
  );
}

export function useSbMessages(): SbMessages {
  return useContext(MessagesContext);
}

/** The theme in use, `system` resolved. */
export function useSbTheme(): SbTheme {
  return useContext(ThemeContext);
}
