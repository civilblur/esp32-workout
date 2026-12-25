import tailwindcss from '@tailwindcss/vite';
import react from '@vitejs/plugin-react';
import { defineConfig } from 'vite';

export default defineConfig({
  plugins: [react(), tailwindcss()],
  server: {
    // DEVELOPMENT's `cargo run` port.
    proxy: { '/api': 'http://127.0.0.1:18788' },
  },
  build: { outDir: 'dist', assetsDir: 'assets' },
});
