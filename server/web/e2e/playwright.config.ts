/** `npm run e2e`: the web app, built and embedded in a real `workoutd`, walked in headless Chromium. */
import { defineConfig } from '@playwright/test';

import { HA, MCP, SIZES, STREAM } from './sizes';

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
  // The walk runs with reduced motion, so every frame it looks at is the end state; the motion spec runs after it on
  // the same server, with motion on.
  projects: [
    ...SIZES.flatMap(({ name, width, height, mobile, port }) => {
      const use = {
        baseURL: `http://127.0.0.1:${port}`,
        viewport: { width, height },
        isMobile: mobile,
        hasTouch: mobile,
      };
      return [
        { name, testMatch: 'walk.spec.ts', use: { ...use, reducedMotion: 'reduce' as const } },
        {
          name: `${name}-motion`,
          testMatch: 'motion.spec.ts',
          dependencies: [name],
          use: { ...use, reducedMotion: 'no-preference' as const },
        },
        // After both, on the same server: it puts the records it needs back itself.
        {
          name: `${name}-session`,
          testMatch: 'session.spec.ts',
          dependencies: [`${name}-motion`],
          use: { ...use, reducedMotion: 'reduce' as const },
        },
      ];
    }),
    // Its own server, so it depends on nothing.
    {
      name: 'stream',
      testMatch: 'stream.spec.ts',
      use: { baseURL: `http://127.0.0.1:${STREAM.port}`, reducedMotion: 'reduce' as const },
    },
    // The Home Assistant screens, drawn for a visual review: their own server, so they depend on nothing. Home Assistant
    // itself is mocked in the page; no service worker, so the page's routes see every request.
    ...HA.sizes.map(({ width, height, mobile }) => ({
      name: `ha-${width}`,
      testMatch: 'ha.spec.ts',
      use: {
        baseURL: `http://127.0.0.1:${HA.port}`,
        viewport: { width, height },
        isMobile: mobile,
        hasTouch: mobile,
        reducedMotion: 'reduce' as const,
        serviceWorkers: 'block' as const,
      },
    })),
    // An MCP token made in Settings and used by a client (plan 2 Task 12): its own server, so it depends on nothing; the
    // second width runs after the first, on the same account.
    ...MCP.sizes.map(({ width, height, mobile }, i) => ({
      name: `mcp-${width}`,
      testMatch: 'mcp.spec.ts',
      dependencies: i === 0 ? [] : [`mcp-${MCP.sizes[0].width}`],
      use: {
        baseURL: `http://127.0.0.1:${MCP.port}`,
        viewport: { width, height },
        isMobile: mobile,
        hasTouch: mobile,
        reducedMotion: 'reduce' as const,
      },
    })),
    // Its own sizes and its own Chromium (with scrollbars), on the desktop server after the motion spec seeded it and
    // the session spec logged on it.
    {
      name: 'layout',
      testMatch: 'layout.spec.ts',
      dependencies: ['desktop-session'],
      use: { baseURL: `http://127.0.0.1:${SIZES[0].port}` },
    },
  ],
});
