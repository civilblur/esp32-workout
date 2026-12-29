import { readFileSync } from 'node:fs';
import { join } from 'node:path';

import { CODE_MS } from './pairingFormat';

// W43: the countdown is the server's code lifetime, which no reply carries.
test("the web's code lifetime is the server's", () => {
  const rust = readFileSync(join(import.meta.dirname, '../../../../../src/slices/devices/pairing.rs'), 'utf8');
  const [, digits] = /^pub const CODE_MS: i64 = ([\d_]+);$/m.exec(rust) ?? [];
  expect(CODE_MS).toBe(Number(digits?.replaceAll('_', '')));
});
