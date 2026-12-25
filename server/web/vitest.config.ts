import react from '@vitejs/plugin-react';
import { defineConfig } from 'vitest/config';

// The local days are Stockholm's (W11), however vitest is started.
process.env.TZ = 'Europe/Stockholm';

export default defineConfig({
  plugins: [react()],
  test: {
    environment: 'jsdom',
    globals: true,
    setupFiles: ['test/setup.ts'],
    include: ['src/**/*.test.{ts,tsx}', 'scripts/**/*.test.ts'],
  },
});
