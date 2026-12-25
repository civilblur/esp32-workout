/**
 * The server harness: Vitest's `globalSetup` builds `workoutd` and runs it for the whole run on its own port with
 * an empty data folder. Never the owner's server (port 8787, the compose volume).
 */
import { execFileSync, spawn, type ChildProcess } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import type { TestProject } from 'vitest/node';

const HOST = '127.0.0.1';
const PORT = 18789;
export const BASE_URL = `http://${HOST}:${PORT}`;
/** An obvious fake, for a server that lives as long as the run. */
export const SETUP_TOKEN = 'test-setup-token-0001';

const SERVER_DIR = fileURLToPath(new URL('../../../', import.meta.url));
const START_TIMEOUT_MS = 10_000;

/** A `fetch` that keeps the server's cookie for its later calls, as a browser would; one jar per call of this. */
export function jarFetch(): typeof fetch {
  let cookie = '';
  return async (input, init) => {
    const headers = new Headers(init?.headers);
    if (cookie !== '') headers.set('cookie', cookie);
    const response = await fetch(input, { ...init, headers });
    for (const set of response.headers.getSetCookie()) {
      const pair = set.split(';', 1)[0]!;
      // Logout answers with an empty value.
      cookie = pair.endsWith('=') ? '' : pair;
    }
    return response;
  };
}

/** Fails when something already listens: the tests would talk to it instead of their own server. */
function assertPortFree(): Promise<void> {
  return new Promise((resolve, reject) => {
    const probe = createServer();
    probe.once('error', () => reject(new Error(`port ${PORT} is taken: another run of the server tests?`)));
    probe.listen(PORT, HOST, () => probe.close(() => resolve()));
  });
}

async function waitForHealth(server: ChildProcess): Promise<void> {
  const end = Date.now() + START_TIMEOUT_MS;
  while (Date.now() < end) {
    if (server.exitCode !== null || server.signalCode !== null) throw new Error('workoutd stopped at start');
    try {
      const response = await fetch(`${BASE_URL}/api/v1/health`, { signal: AbortSignal.timeout(1_000) });
      if (response.ok) return;
    } catch {
      // Not listening yet.
    }
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  throw new Error(`workoutd did not answer within ${START_TIMEOUT_MS} ms`);
}

export default async function setup(project: TestProject): Promise<() => Promise<void>> {
  // The binary is looked for in `server/target`, wherever the caller's cargo builds.
  const env: NodeJS.ProcessEnv = { ...process.env };
  delete env.CARGO_TARGET_DIR;
  execFileSync('cargo', ['build', '--locked'], { cwd: SERVER_DIR, env, stdio: 'inherit' });
  await assertPortFree();

  const dataDir = await mkdtemp(join(tmpdir(), 'workoutd-web-test-'));
  const server = spawn(join(SERVER_DIR, 'target/debug/workoutd'), [], {
    env: {
      ...env,
      WORKOUT_DATA_DIR: dataDir,
      WORKOUT_LISTEN: `${HOST}:${PORT}`,
      WORKOUTD_SETUP_TOKEN: SETUP_TOKEN,
    },
    stdio: ['ignore', 'ignore', 'pipe'],
  });
  const stderr: Buffer[] = [];
  server.stderr?.on('data', (chunk: Buffer) => stderr.push(chunk));
  const exited = new Promise<void>((resolve) => {
    server.once('exit', () => resolve());
    server.once('error', () => resolve());
  });
  const killOnExit = () => server.kill('SIGKILL');
  process.once('exit', killOnExit);

  const printStderr = () => process.stderr.write(`workoutd's stderr:\n${Buffer.concat(stderr).toString()}`);
  const stop = async () => {
    server.kill('SIGTERM');
    await exited;
    process.off('exit', killOnExit);
    await rm(dataDir, { recursive: true, force: true });
  };

  try {
    await waitForHealth(server);
  } catch (error) {
    await stop();
    printStderr();
    throw error;
  }

  return async () => {
    await stop();
    if (project.vitest.state.getFailedFilepaths().length > 0) printStderr();
  };
}
