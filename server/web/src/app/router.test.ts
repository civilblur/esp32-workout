import { block, closeMark, hrefOf, navigate, openMark, parseRoute, redirect, replaceMark, type Route } from './router';

afterEach(() => history.replaceState(null, '', '/'));

const routes: Route[] = [
  { name: 'dashboard' },
  { name: 'stats', range: '4w' },
  { name: 'stats', range: '12w' },
  { name: 'stats', range: '6m' },
  { name: 'stats', range: '1y' },
  { name: 'stats', range: 'all' },
  { name: 'routines' },
  { name: 'routine', id: 'new' },
  { name: 'routine', id: '0123456789abcdef0123456789abcdef' },
  { name: 'exercises' },
  { name: 'exercise', id: 'new' },
  { name: 'exercise', id: 'a b/c' },
  { name: 'equipment' },
  { name: 'settings' },
  { name: 'more' },
  { name: 'session', routineId: null, variant: null },
  { name: 'session', routineId: '6d2f1c399b65dab6321179a97a869753', variant: 2 },
  { name: 'session', routineId: '6d2f1c399b65dab6321179a97a869753', variant: null },
  { name: 'session_detail', id: '0123456789abcdef0123456789abcdef' },
  { name: 'not_found' },
];

const parse = (href: string) => {
  const url = new URL(href, 'http://localhost');
  return parseRoute(url.pathname, url.search);
};

test('every route parses back from its href', () => {
  for (const route of routes) expect(parse(hrefOf(route))).toEqual(route);
});

test('what is no route, and a range that is none', () => {
  expect(parse('/nope')).toEqual({ name: 'not_found' });
  expect(parse('/routines/a/b')).toEqual({ name: 'not_found' });
  expect(parse('/settings/x')).toEqual({ name: 'not_found' });
  expect(parse('/exercises/%E0%A4%A')).toEqual({ name: 'not_found' });
  expect(parse('/routines/')).toEqual({ name: 'routines' });
  expect(parse('/stats?range=1y')).toEqual({ name: 'stats', range: '1y' });
  expect(parse('/stats?range=2y')).toEqual({ name: 'stats', range: '12w' });
  expect(parse('/stats')).toEqual({ name: 'stats', range: '12w' });
  expect(hrefOf({ name: 'stats', range: '12w' })).toBe('/stats');
});

test('the session page and a session detail', () => {
  expect(hrefOf({ name: 'session', routineId: null, variant: null })).toBe('/session');
  expect(hrefOf({ name: 'session', routineId: 'b', variant: 1 })).toBe('/session?routine=b&variant=1');
  expect(hrefOf({ name: 'session_detail', id: 'a' })).toBe('/sessions/a');
  expect(parse('/session?routine=b&variant=0')).toEqual({ name: 'session', routineId: 'b', variant: null });
  expect(parse('/session?routine=b&variant=x')).toEqual({ name: 'session', routineId: 'b', variant: null });
  expect(parse('/session?variant=2')).toEqual({ name: 'session', routineId: null, variant: null });
  expect(parse('/session/x')).toEqual({ name: 'not_found' });
  expect(parse('/sessions')).toEqual({ name: 'not_found' });
});

test('navigate pushes an entry, redirect replaces it, and the same page is not pushed twice', () => {
  const before = history.length;
  navigate('/stats?range=1y');
  expect(location.pathname + location.search).toBe('/stats?range=1y');
  navigate('/stats?range=1y');
  expect(history.length).toBe(before + 1);
  redirect('/routines');
  expect(location.pathname).toBe('/routines');
  expect(history.length).toBe(before + 1);
});

test('without a mark there is nothing to close', () => {
  const then = vi.fn();
  redirect('/routines');
  closeMark(then);
  expect(then).toHaveBeenCalledTimes(1);
});

test('a marked entry is the same page: closing it goes back once', async () => {
  redirect('/routines/a');
  const before = history.length;
  openMark('row');
  expect(history.length).toBe(before + 1);
  expect(location.pathname).toBe('/routines/a');
  replaceMark('other');
  expect(history.state).toMatchObject({ mark: 'other' });
  const then = vi.fn();
  closeMark(then);
  closeMark(then);
  expect(then).not.toHaveBeenCalled();
});

test('every blocker is asked, the newest first, and leaving it keeps the older one', () => {
  redirect('/routines');
  const asked: string[] = [];
  let proceed = () => {};
  const blocker = (name: string) => (next: () => void) => {
    asked.push(name);
    proceed = next;
  };
  const older = block(blocker('page'));
  const newer = block(blocker('layer'));
  navigate('/stats');
  proceed();
  expect(location.pathname).toBe('/routines');
  proceed();
  expect(location.pathname).toBe('/stats');
  expect(asked).toEqual(['layer', 'page']);
  newer();
  navigate('/settings');
  expect(asked).toEqual(['layer', 'page', 'page']);
  older();
  navigate('/settings');
  expect(location.pathname).toBe('/settings');
});
