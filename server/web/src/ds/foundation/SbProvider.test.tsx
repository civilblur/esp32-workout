import { render, renderHook } from '@testing-library/react';
import type { ReactNode } from 'react';
import { setPrefersLight } from '../../../test/setup';
import { sbMessagesEn } from '../locales/en';
import { SbProvider, useSbMessages, useSbTheme, type SbMessagesOverride } from './SbProvider';

const theme = () => document.documentElement.dataset.theme;

test('system theme follows the preference', () => {
  setPrefersLight(true);
  render(<SbProvider theme="system">x</SbProvider>);
  expect(theme()).toBe('light');
});

test('dark without a preference', () => {
  setPrefersLight(false);
  render(<SbProvider>x</SbProvider>);
  expect(theme()).toBe('dark');
});

test('system theme follows a later change', () => {
  const { result } = renderHook(useSbTheme, {
    wrapper: ({ children }: { children: ReactNode }) => <SbProvider theme="system">{children}</SbProvider>,
  });
  expect(result.current).toBe('dark');
  setPrefersLight(true);
  expect(result.current).toBe('light');
  expect(theme()).toBe('light');
});

test('a set theme ignores the preference', () => {
  setPrefersLight(true);
  render(<SbProvider theme="dark">x</SbProvider>);
  expect(theme()).toBe('dark');
});

test('messages fall back to the catalog', () => {
  const messages: SbMessagesOverride = { layer: { close: 'Shut' } };
  const { result } = renderHook(useSbMessages, {
    wrapper: ({ children }: { children: ReactNode }) => <SbProvider messages={messages}>{children}</SbProvider>,
  });
  expect(result.current.layer.close).toBe('Shut');
  expect(result.current.table.showMore(3)).toBe('SHOW 3 MORE');
  expect(result.current.confirm.cancel).toBe('CANCEL');
});

test('without a provider: the catalog and dark', () => {
  expect(renderHook(useSbMessages).result.current).toBe(sbMessagesEn);
  expect(renderHook(useSbTheme).result.current).toBe('dark');
  expect(sbMessagesEn.layer.close).toBe('Close');
  expect(sbMessagesEn.chart.noData).toBe('No data in this range');
});
