import tailwindcss from '@tailwindcss/vite';
import react from '@vitejs/plugin-react';
import { createHash } from 'node:crypto';
import { defineConfig, type Plugin } from 'vite';

/** Puts a hash of everything the build emits into the service worker, which names its cache with it (W18). */
function buildHash(): Plugin {
  return {
    name: 'sw-build-hash',
    apply: 'build',
    enforce: 'post',
    generateBundle(_options, bundle) {
      const worker = bundle['sw.js'];
      if (worker?.type !== 'chunk') this.error('no sw.js in the bundle');
      const hash = createHash('sha256');
      for (const name of Object.keys(bundle).sort()) {
        const file = bundle[name]!;
        hash.update(name).update(file.type === 'chunk' ? file.code : file.source);
      }
      worker.code = worker.code.replaceAll('__BUILD_HASH__', hash.digest('hex').slice(0, 12));
    },
  };
}

export default defineConfig({
  plugins: [react(), tailwindcss(), buildHash()],
  server: {
    // DEVELOPMENT's `cargo run` port.
    // `ws`: the changes stream. The Host header stays the page's (the string form would rewrite it): the server
    // refuses a stream whose Origin does not name it.
    proxy: { '/api': { target: 'http://127.0.0.1:18788', ws: true } },
  },
  build: {
    outDir: 'dist',
    assetsDir: 'assets',
    rolldownOptions: {
      input: { main: 'index.html', sw: 'src/pwa/sw.ts' },
      // The worker keeps one name: the browser finds it again at /sw.js.
      output: { entryFileNames: (chunk) => (chunk.name === 'sw' ? 'sw.js' : 'assets/[name]-[hash].js') },
    },
  },
});
