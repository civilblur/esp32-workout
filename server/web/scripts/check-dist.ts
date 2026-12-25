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

export function findDistProblems(files: Record<string, string>): string[] {
  const problems = REQUIRED.filter((path) => !(path in files)).map((path) => `${path}: missing`);
  for (const [path, text] of Object.entries(files)) {
    if (path === 'sw.js' && MODULE_STATEMENT.test(text)) {
      problems.push(`${path}: holds an import or export; it must be a classic script`);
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
