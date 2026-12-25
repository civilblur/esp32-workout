// Run after `vite build`: what must hold for the bundle that the server embeds.
import { readdirSync, readFileSync } from 'node:fs';
import { join, relative } from 'node:path';
import { pathToFileURL } from 'node:url';

const REQUIRED = ['index.html', 'sw.js'];
/** The fake credentials of the tests, and the session cookie with a value. */
const SECRETS = ['test-setup-token', 'secret1', 'secret2', 'sibyl_session='];
// The dev-only page: its chunk, its path, and the examples modules it loads by path.
const SHOWCASE_PATH = /showcase/i;
const SHOWCASE_TEXT = ['__showcase', '.examples.tsx'];
/** An ES `import` or `export` statement; a classic worker script has none. `importScripts` is fine. */
const MODULE_STATEMENT =
  /(?:^|[;{}\n])\s*(?:import\s*(?:["'{*]|[\w$]+\s*(?:,|\bfrom\b))|export\s*(?:[{*]|(?:default|const|let|var|function|class|async)\b))/;

/** Service workers refuse `import()` when it runs, not when they install. */
const DYNAMIC_IMPORT = /\bimport\s*\(/;
/** vite.config.ts replaces it; left in, every build would share one cache name. */
const BUILD_HASH = '__BUILD_HASH__';

export function findDistProblems(files: Record<string, string>): string[] {
  const problems = REQUIRED.filter((path) => !(path in files)).map((path) => `${path}: missing`);
  for (const [path, text] of Object.entries(files)) {
    if (path === 'sw.js') {
      if (MODULE_STATEMENT.test(text) || DYNAMIC_IMPORT.test(text)) {
        problems.push(`${path}: holds an import or export; it must be a classic script`);
      }
      if (text.includes(BUILD_HASH)) problems.push(`${path}: holds ${BUILD_HASH}; the build did not fill it in`);
    }
    for (const secret of SECRETS) {
      if (text.includes(secret)) problems.push(`${path}: holds the secret ${secret}`);
    }
    if (SHOWCASE_PATH.test(path) || SHOWCASE_TEXT.some((mark) => text.includes(mark))) {
      problems.push(`${path}: holds the showcase`);
    }
  }
  return problems;
}

function readDist(folder: string): Record<string, string> {
  const files: Record<string, string> = {};
  for (const entry of readdirSync(folder, { recursive: true, withFileTypes: true })) {
    if (!entry.isFile()) continue;
    const path = join(entry.parentPath, entry.name);
    files[relative(folder, path)] = readFileSync(path, 'utf8');
  }
  return files;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const problems = findDistProblems(readDist('dist'));
  for (const problem of problems) console.error(`check-dist: ${problem}`);
  if (problems.length > 0) process.exit(1);
  console.log('check-dist: ok');
}
