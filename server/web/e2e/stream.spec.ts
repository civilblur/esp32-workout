/**
 * The changes stream in a real browser, under the server's CSP and its `Origin` check: a routine renamed outside an
 * open, logged-in page shows on it at once. On this page the replica's own refresh is 60 s away. Its own server
 * (`sizes.ts`), so it runs alone.
 */
import { randomBytes } from 'node:crypto';

import { expect, test } from '@playwright/test';

import type { ChangesPage } from '../src/api/types';
import { STREAM } from './sizes';

const USERNAME = 'e2e-stream';

test('a change made elsewhere reaches the open page through the changes stream', async ({ page, request }) => {
  const password = randomBytes(12).toString('hex');
  // The page's context holds this session. The token stays out of the assertion's output.
  const made = await page.context().request.post('/api/v1/setup', {
    data: { username: USERNAME, password, setup_token: process.env[STREAM.tokenVar] },
  });
  expect(made.status()).toBe(201);
  // A second session, outside the page.
  expect((await request.post('/api/v1/login', { data: { username: USERNAME, password } })).status()).toBe(200);
  const held = (await (await request.get('/api/v1/changes?since=0&limit=500')).json()) as ChangesPage;
  const routine = held.records.find((record) => record.kind === 'routine' && !record.hidden)!;
  const name = routine.data.name as string;

  const opened = page.waitForEvent('websocket');
  await page.goto('/routines');
  const stream = await opened;
  expect(new URL(stream.url()).pathname).toBe('/api/v1/stream');
  // Its first message: the server took the upgrade.
  await stream.waitForEvent('framereceived');
  await expect(page.getByText(name, { exact: true })).toBeVisible();

  const renamed = `${name} streamed`;
  const written = await request.post('/api/v1/records', {
    data: {
      records: [
        {
          id: routine.id,
          kind: routine.kind,
          hidden: false,
          data: { ...routine.data, name: renamed },
          base_change_no: routine.change_no,
        },
      ],
    },
  });
  expect(written.ok(), await written.text()).toBe(true);
  await expect(page.getByText(renamed, { exact: true })).toBeVisible({ timeout: 5_000 });
});
