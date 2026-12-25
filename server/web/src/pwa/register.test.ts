import { registerServiceWorker } from './register';

const register = vi.fn(() => Promise.resolve());

beforeEach(() => {
  register.mockClear();
  Object.defineProperty(navigator, 'serviceWorker', { configurable: true, value: { register } });
});

afterEach(() => {
  vi.unstubAllEnvs();
  vi.unstubAllGlobals();
  Reflect.deleteProperty(navigator, 'serviceWorker');
});

test.each([
  [true, true, 1],
  [false, true, 0],
  [true, false, 0],
])('production %s, secure %s → %s registrations (W18)', (prod, secure, calls) => {
  vi.stubEnv('PROD', prod);
  vi.stubGlobal('isSecureContext', secure);
  registerServiceWorker();
  expect(register).toHaveBeenCalledTimes(calls);
});

test('a browser without service workers registers nothing', () => {
  Reflect.deleteProperty(navigator, 'serviceWorker');
  vi.stubEnv('PROD', true);
  vi.stubGlobal('isSecureContext', true);
  expect(() => registerServiceWorker()).not.toThrow();
  expect(register).not.toHaveBeenCalled();
});
