import { swStrategy } from './strategy';

test.each([
  ['http://h/api/v1/me', 'cors', 'network-only'],
  ['http://h/assets/a-1.js', 'no-cors', 'cache-first'],
  ['http://h/routines', 'navigate', 'network-first'],
  ['http://other/x.js', 'no-cors', 'network-only'],
  ['http://h/api', 'navigate', 'network-only'],
  ['http://h/icon.svg', 'no-cors', 'network-only'],
  ['http://other/assets/a-1.js', 'no-cors', 'network-only'],
])('%s %s → %s', (u, mode, want) => expect(swStrategy(new URL(u), mode as RequestMode, 'http://h')).toBe(want));
