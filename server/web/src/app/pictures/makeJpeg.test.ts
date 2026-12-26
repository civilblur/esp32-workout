import { makeJpeg, type ImageCodec } from './makeJpeg';

const KIB = 1024;

/** A picture of `width` × `height` whose JPEG at a quality has the given size. */
function fakeCodec(width: number, height: number, sizes: Record<number, number> = {}) {
  const draw = vi.fn();
  const close = vi.fn();
  const encoded: { quality: number; side: [number, number]; blob: Blob }[] = [];
  const codec: ImageCodec = {
    decode: vi.fn(async () => ({ width, height, draw, close })),
    encode: async (canvas, quality) => {
      const blob = new Blob([new Uint8Array(sizes[quality] ?? KIB)], { type: 'image/jpeg' });
      encoded.push({ quality, side: [canvas.width, canvas.height], blob });
      return blob;
    },
  };
  return { codec, draw, close, encoded };
}

beforeEach(() => {
  vi.spyOn(HTMLCanvasElement.prototype, 'getContext').mockReturnValue({} as never);
});
afterEach(() => void vi.restoreAllMocks());

const file = new Blob(['picture']);

test('makeJpeg crops the centred square and scales to 480', async () => {
  const { codec, draw, encoded } = fakeCodec(3000, 2000);
  await makeJpeg(file, codec);
  expect(draw).toHaveBeenCalledExactlyOnceWith(expect.anything(), 500, 0, 2000, 480);
  expect(encoded.map((e) => [e.quality, e.side])).toEqual([[0.85, [480, 480]]]);
});

test('a small square keeps its size', async () => {
  const { codec, draw, encoded } = fakeCodec(300, 400);
  await makeJpeg(file, codec);
  expect(draw).toHaveBeenCalledExactlyOnceWith(expect.anything(), 0, 50, 300, 300);
  expect(encoded[0]!.side).toEqual([300, 300]);
});

test('under 120 px is refused', async () => {
  const refused = fakeCodec(119, 800);
  await expect(makeJpeg(file, refused.codec)).rejects.toMatchObject({ code: 'too_small' });
  expect(refused.close).toHaveBeenCalledOnce();
  await expect(makeJpeg(file, fakeCodec(120, 800).codec)).resolves.toBeInstanceOf(Blob);
});

test('lowers the quality until it fits', async () => {
  const { codec, encoded } = fakeCodec(800, 800, { 0.85: 300 * KIB, 0.7: 200 * KIB });
  const jpeg = await makeJpeg(file, codec);
  expect(encoded.map((e) => e.quality)).toEqual([0.85, 0.7]);
  expect(jpeg).toBe(encoded[1]!.blob);
});

test('a picture that never fits is refused', async () => {
  const size = 256 * KIB + 1;
  const { codec, encoded } = fakeCodec(800, 800, { 0.85: size, 0.7: size, 0.5: size });
  await expect(makeJpeg(file, codec)).rejects.toMatchObject({ code: 'too_large' });
  expect(encoded.map((e) => e.quality)).toEqual([0.85, 0.7, 0.5]);
});

test('over 20 MB is refused', async () => {
  const { codec } = fakeCodec(800, 800);
  const big = new Blob(['x']);
  Object.defineProperty(big, 'size', { value: 20 * KIB * KIB + 1 });
  await expect(makeJpeg(big, codec)).rejects.toMatchObject({ code: 'too_large' });
  expect(codec.decode).not.toHaveBeenCalled();
});

test('what cannot be decoded is refused', async () => {
  const { codec } = fakeCodec(800, 800);
  vi.mocked(codec.decode).mockRejectedValue(new Error('not an image'));
  await expect(makeJpeg(file, codec)).rejects.toMatchObject({ code: 'unreadable' });
});
