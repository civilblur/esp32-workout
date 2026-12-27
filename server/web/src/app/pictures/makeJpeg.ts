/** An uploaded picture as the server takes it: a square JPEG of at most 480 px and 256 KiB, made in the browser. */

const MAX_FILE_BYTES = 20 * 1024 * 1024;
const MAX_JPEG_BYTES = 256 * 1024;
const MIN_SIDE = 120;
const MAX_SIDE = 480;
const QUALITIES = [0.85, 0.7, 0.5];

export interface ImageCodec {
  decode(file: Blob): Promise<{
    width: number;
    height: number;
    /** The square at (`sx`, `sy`) of `side` px, drawn `size` × `size` from the canvas's corner. */
    draw(ctx: CanvasRenderingContext2D, sx: number, sy: number, side: number, size: number): void;
    /** Frees the decoded picture. */
    close(): void;
  }>;
  encode(canvas: HTMLCanvasElement, quality: number): Promise<Blob>;
}

export class MakeJpegError extends Error {
  constructor(readonly code: 'too_large' | 'unreadable' | 'too_small') {
    super(code);
    this.name = 'MakeJpegError';
  }
}

const browserCodec: ImageCodec = {
  async decode(file) {
    const bitmap = await createImageBitmap(file);
    return {
      width: bitmap.width,
      height: bitmap.height,
      draw(ctx, sx, sy, side, size) {
        // A JPEG has no transparency: what is see-through would come out black.
        ctx.fillStyle = 'white';
        ctx.fillRect(0, 0, size, size);
        ctx.imageSmoothingQuality = 'high';
        ctx.drawImage(bitmap, sx, sy, side, side, 0, 0, size, size);
      },
      close: () => bitmap.close(),
    };
  },
  encode: (canvas, quality) =>
    new Promise((resolve, reject) => {
      canvas.toBlob((blob) => (blob ? resolve(blob) : reject(new MakeJpegError('unreadable'))), 'image/jpeg', quality);
    }),
};

/** The centred square of the picture, scaled down to 480 px, at the first quality that fits. */
export async function makeJpeg(file: Blob, codec: ImageCodec = browserCodec): Promise<Blob> {
  if (file.size > MAX_FILE_BYTES) throw new MakeJpegError('too_large');
  const image = await codec.decode(file).catch(() => {
    throw new MakeJpegError('unreadable');
  });
  try {
    const side = Math.min(image.width, image.height);
    if (side < MIN_SIDE) throw new MakeJpegError('too_small');
    const size = Math.min(side, MAX_SIDE);
    const canvas = document.createElement('canvas');
    canvas.width = size;
    canvas.height = size;
    const ctx = canvas.getContext('2d');
    if (!ctx) throw new MakeJpegError('unreadable');
    image.draw(ctx, Math.floor((image.width - side) / 2), Math.floor((image.height - side) / 2), side, size);
    for (const quality of QUALITIES) {
      const jpeg = await codec.encode(canvas, quality);
      if (jpeg.size <= MAX_JPEG_BYTES) return jpeg;
    }
    throw new MakeJpegError('too_large');
  } finally {
    image.close();
  }
}
