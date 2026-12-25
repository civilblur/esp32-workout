/**
 * The end-to-end walk's `globalSetup`: one `workoutd` per window size, each with an empty data folder, so both walks
 * start at FIRST ACCOUNT. Never the owner's server (port 8787, the compose volume). The setup token is read from each
 * server's log and handed to the tests through the environment; it is never printed.
 */
import { execFileSync, spawn } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

import { SIZES } from './sizes';

const SERVER_DIR = fileURLToPath(new URL('../../', import.meta.url));
const START_TIMEOUT_MS = 10_000;
const TOKEN_LINE = /^setup token: (\S+)$/m;

/** Fails when something already listens: the walk would talk to it instead of its own server. */
function assertPortFree(port: number): Promise<void> {
  return new Promise((resolve, reject) => {
    const probe = createServer();
    probe.once('error', () => reject(new Error(`port ${port} is taken: another end-to-end walk?`)));
    probe.listen(port, '127.0.0.1', () => probe.close(() => resolve()));
  });
}

async function startServer(port: number, env: NodeJS.ProcessEnv) {
  await assertPortFree(port);
  const dataDir = await mkdtemp(join(tmpdir(), 'workoutd-e2e-'));
  const server = spawn(join(SERVER_DIR, 'target/debug/workoutd'), [], {
    env: { ...env, WORKOUT_DATA_DIR: dataDir, WORKOUT_LISTEN: `127.0.0.1:${port}` },
    stdio: ['ignore', 'ignore', 'pipe'],
  });
  let log = '';
  server.stderr.on('data', (chunk: Buffer) => (log += chunk.toString()));
  const exited = new Promise<void>((resolve) => {
    server.once('exit', () => resolve());
    server.once('error', () => resolve());
  });
  const killOnExit = () => server.kill('SIGKILL');
  process.once('exit', killOnExit);
  const stop = async () => {
    server.kill('SIGTERM');
    await exited;
    process.off('exit', killOnExit);
    await rm(dataDir, { recursive: true, force: true });
  };

  const end = Date.now() + START_TIMEOUT_MS;
  while (Date.now() < end && server.exitCode === null && server.signalCode === null) {
    const token = TOKEN_LINE.exec(log)?.[1];
    if (token !== undefined) {
      const up = await fetch(`http://127.0.0.1:${port}/api/v1/health`, { signal: AbortSignal.timeout(1_000) }).then(
        (response) => response.ok,
        () => false,
      );
      if (up) return { token, stop };
    }
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  await stop();
  throw new Error(`workoutd on port ${port} did not start:\n${log.replace(TOKEN_LINE, 'setup token: ***')}`);
}

export default async function setup(): Promise<() => Promise<void>> {
  // The binary is looked for in `server/target`, wherever the caller's cargo builds; the token is the server's own.
  const env: NodeJS.ProcessEnv = { ...process.env };
  delete env.CARGO_TARGET_DIR;
  delete env.WORKOUTD_SETUP_TOKEN;
  execFileSync('cargo', ['build', '--locked'], { cwd: SERVER_DIR, env, stdio: 'inherit' });

  const stops: (() => Promise<void>)[] = [];
  const stopAll = async () => {
    await Promise.all(stops.map((stop) => stop()));
  };
  try {
    for (const size of SIZES) {
      const { token, stop } = await startServer(size.port, env);
      stops.push(stop);
      process.env[size.tokenVar] = token;
    }
  } catch (error) {
    await stopAll();
    throw error;
  }
  return stopAll;
}
