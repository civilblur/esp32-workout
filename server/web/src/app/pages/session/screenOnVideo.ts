/**
 * The screen-on video (GLOSSARY): where the screen wake lock is missing (plain HTTP), a muted, looping inline video
 * playing keeps a phone's screen on, as a playing video does. It is drawn from a canvas (`captureStream`), so the app
 * carries no video file. Hidden: a 2 px square at the window's corner, all but transparent, and outside the read-out
 * page. Played at once where the browser lets a muted video play, else from the next tap or key.
 */

/** The canvas changes this often: a stream from a canvas that never changes sends no frames. */
const FRAME_MS = 1000;
const GESTURES = ['pointerdown', 'keydown'] as const;

export interface ScreenOnVideo {
  /** Stops it and takes it out of the page. */
  stop(): void;
}

type CaptureCanvas = HTMLCanvasElement & { captureStream?: (frameRate?: number) => MediaStream };

/** Whether this browser can draw the video: a canvas stream and a video element. */
export function canPlayScreenOnVideo(): boolean {
  if (typeof document === 'undefined' || typeof HTMLCanvasElement === 'undefined') return false;
  return typeof (HTMLCanvasElement.prototype as CaptureCanvas).captureStream === 'function';
}

/** Starts the video; `null` where the browser cannot draw it. */
export function startScreenOnVideo(): ScreenOnVideo | null {
  if (!canPlayScreenOnVideo()) return null;
  const canvas = document.createElement('canvas') as CaptureCanvas;
  canvas.width = 2;
  canvas.height = 2;
  const context = canvas.getContext('2d');
  let stream: MediaStream;
  try {
    stream = canvas.captureStream!(1);
  } catch {
    return null;
  }
  let frame = 0;
  const draw = () => {
    if (!context) return;
    frame = 1 - frame;
    context.fillStyle = frame === 0 ? 'rgb(0 0 0)' : 'rgb(1 1 1)';
    context.fillRect(0, 0, 2, 2);
  };
  draw();
  const timer = window.setInterval(draw, FRAME_MS);

  const video = document.createElement('video');
  video.muted = true;
  video.defaultMuted = true;
  video.loop = true;
  video.playsInline = true;
  video.setAttribute('muted', '');
  video.setAttribute('playsinline', '');
  video.setAttribute('aria-hidden', 'true');
  video.setAttribute('data-screen-on', '');
  video.tabIndex = -1;
  Object.assign(video.style, {
    position: 'fixed',
    left: '0',
    bottom: '0',
    width: '2px',
    height: '2px',
    opacity: '0.01',
    pointerEvents: 'none',
  });
  video.srcObject = stream;
  document.body.append(video);

  const play = () => {
    if (!video.paused) return;
    // Refused without a tap: the next tap tries again.
    void video.play()?.catch(() => {});
  };
  // In the capture phase: a control that stops the event still counts.
  for (const event of GESTURES) document.addEventListener(event, play, true);
  // A phone may pause it while the page is hidden.
  const onVisibility = () => {
    if (document.visibilityState === 'visible') play();
  };
  document.addEventListener('visibilitychange', onVisibility);
  play();

  return {
    stop() {
      for (const event of GESTURES) document.removeEventListener(event, play, true);
      document.removeEventListener('visibilitychange', onVisibility);
      window.clearInterval(timer);
      video.pause();
      video.srcObject = null;
      for (const track of stream.getTracks()) track.stop();
      video.remove();
    },
  };
}
