import { newId } from './ids';

test('an id is 32 lowercase hex and new each time', () => {
  const made = new Set(Array.from({ length: 100 }, newId));
  expect(made.size).toBe(100);
  for (const id of made) expect(id).toMatch(/^[0-9a-f]{32}$/);
});

test('every byte takes two digits', () => {
  vi.spyOn(crypto, 'getRandomValues').mockImplementationOnce((array) => {
    (array as Uint8Array).set([0, 1, 15, 16, 255]);
    return array;
  });
  expect(newId()).toBe('00010f10ff' + '0'.repeat(22));
});
