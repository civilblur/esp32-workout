/** `npm run e2e`: the web app, built and embedded in a real `workoutd`, walked in headless Chromium. */
import { defineConfig } from '@playwright/test';

import { SIZES } from './sizes';

export default defineConfig({
  testDir: '.',
  outputDir: '../test-results',
  globalSetup: './servers.ts',
  workers: 1,
  retries: 0,
  forbidOnly: true,
  reporter: 'list',
  timeout: 60_000,
  expect: { timeout: 10_000 },
  projects: SIZES.map(({ name, width, height, mobile, port }) => ({
    name,
    use: {
      baseURL: `http://127.0.0.1:${port}`,
      viewport: { width, height },
      isMobile: mobile,
      hasTouch: mobile,
    },
  })),
});
