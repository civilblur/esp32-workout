import { copy } from './app/copy';

/** The entry renders the app, or in development the showcase at /__showcase. */
async function open(path: string): Promise<void> {
  history.replaceState(null, '', path);
  document.body.innerHTML = '<div id="root"></div>';
  vi.resetModules();
  await import('./main');
}

afterEach(() => {
  history.replaceState(null, '', '/');
});

test('the app, under the provider', async () => {
  await open('/');
  await vi.waitFor(() => expect(document.querySelector('h1')).not.toBeNull());
  expect(document.querySelector('input[type="radio"]')).toBeNull();
  expect(document.documentElement.dataset.theme).toBe('dark');
});

test('the showcase at /__showcase', async () => {
  await open('/__showcase');
  await vi.waitFor(() => expect(document.querySelector('input[type="radio"]')).not.toBeNull());
  // The showcase has headings of its own (SbHeading's examples): the app is told by its words.
  expect(document.body).not.toHaveTextContent(copy.brand);
});
