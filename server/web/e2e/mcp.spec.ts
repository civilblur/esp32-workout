/**
 * An MCP token from Settings to a client and back (plan 2 Task 12): log in, make a token in Settings → MCP TOKENS,
 * read it from the layer, call the MCP endpoint with it in both eras (Playwright's `request`, which sends no `Origin`,
 * as an assistant does), REMOVE it in the page, and the next call is refused. Its own server (`sizes.ts` `MCP`); the
 * second width logs into the account the first made. Screenshots: `test-results/screens/<project>/`.
 */
import { expect, test, type APIRequestContext, type Page } from '@playwright/test';

import { copy } from '../src/app/copy';
import { MCP } from './sizes';

const USERNAME = 'e2e-mcp';
const PASSWORD = process.env.E2E_PASSWORD!;
const MODERN = '2026-07-28';
const LEGACY = '2025-06-18';
const words = copy.mcpTokens;

async function shot(page: Page, name: string) {
  const { outputDir, name: size } = test.info().project;
  await page.screenshot({ path: `${outputDir}/screens/${size}/mcp-${name}.png` });
}

async function logIn(page: Page) {
  const request = page.context().request;
  const made = await request.post('/api/v1/setup', {
    data: { username: USERNAME, password: PASSWORD, setup_token: process.env[MCP.tokenVar] },
  });
  if (made.status() !== 201) {
    expect((await request.post('/api/v1/login', { data: { username: USERNAME, password: PASSWORD } })).status()).toBe(200);
  }
}

/** One JSON-RPC call to `/mcp` with the token, in the modern era unless `legacy`. */
function rpc(request: APIRequestContext, token: string, method: string, params: Record<string, unknown>, legacy = false) {
  const headers: Record<string, string> = {
    authorization: `Bearer ${token}`,
    accept: 'application/json, text/event-stream',
    'mcp-protocol-version': legacy ? LEGACY : MODERN,
  };
  if (!legacy) {
    headers['mcp-method'] = method;
    if (typeof params.name === 'string') headers['mcp-name'] = params.name;
    params = {
      ...params,
      _meta: {
        'io.modelcontextprotocol/protocolVersion': MODERN,
        'io.modelcontextprotocol/clientCapabilities': {},
      },
    };
  }
  return request.post('/mcp', { headers, data: { jsonrpc: '2.0', id: 1, method, params } });
}

test('a token made in Settings opens the MCP endpoint until it is removed', async ({ page, playwright }) => {
  await logIn(page);
  const name = `e2e ${test.info().project.name}`;
  await page.goto('/settings');
  const card = page.getByRole('region', { name: words.title });
  await card.getByRole('button', { name: words.newToken, exact: true }).click();
  const layer = page.getByRole('dialog', { name: words.newToken });
  await layer.getByRole('textbox', { name: words.name, exact: true }).fill(name);
  await layer.getByRole('button', { name: words.makeToken, exact: true }).click();
  const shown = layer.getByText(/^sibyl_mcp_[0-9a-f]{64}$/);
  await expect(shown).toBeVisible();
  await expect(layer.getByText(words.shownOnce)).toBeVisible();
  await shot(page, 'made');
  const token = (await shown.textContent())!;
  await layer.getByRole('button', { name: words.done, exact: true }).click();
  await expect(page.getByRole('dialog', { name: words.newToken })).toBeHidden();
  await expect(page.getByText(token)).toHaveCount(0);
  const row = card.getByRole('listitem').filter({ hasText: name });
  await expect(row).toContainText(words.neverUsed);

  // A client of its own: no cookie, no Origin.
  const client = await playwright.request.newContext({ baseURL: `http://127.0.0.1:${MCP.port}` });
  const listed = await rpc(client, token, 'tools/call', { name: 'list_exercises', arguments: {} });
  expect(listed.status(), await listed.text()).toBe(200);
  const result = (await listed.json()).result;
  expect(result.isError).toBe(false);
  expect(result.structuredContent.exercises).toHaveLength(15);
  const legacy = await rpc(
    client,
    token,
    'initialize',
    { protocolVersion: LEGACY, capabilities: {}, clientInfo: { name: 'e2e', version: '1' } },
    true,
  );
  expect(legacy.status(), await legacy.text()).toBe(200);
  expect((await legacy.json()).result.protocolVersion).toBe(LEGACY);

  // The list shows the use.
  await page.reload();
  await expect(row).toContainText(words.lastUsed(''));
  await row.scrollIntoViewIfNeeded();
  await shot(page, 'used');

  await row.getByRole('button', { name: words.removeToken(name), exact: true }).click();
  const confirm = page.getByRole('alertdialog', { name: words.removeTitle(name) });
  await shot(page, 'remove');
  await confirm.getByRole('button', { name: words.remove, exact: true }).click();
  await expect(row).toHaveCount(0);

  const refused = await rpc(client, token, 'tools/call', { name: 'list_exercises', arguments: {} });
  expect(refused.status()).toBe(401);
  expect(refused.headers()['www-authenticate']).toMatch(/^Bearer/);
  await client.dispose();
});
