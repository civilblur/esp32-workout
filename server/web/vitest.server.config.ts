import { defineConfig } from 'vitest/config';

/** The tests against a real `workoutd`: `npm run test:server`. One server for the run, so one file at a time. */
export default defineConfig({
  test: {
    environment: 'node',
    globals: true,
    include: ['test/server/**/*.server.test.ts'],
    globalSetup: ['test/server/harness.ts'],
    fileParallelism: false,
    // The debug build is slow at the password routes.
    testTimeout: 30_000,
  },
});
