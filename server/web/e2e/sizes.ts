/** The two window sizes the walk is done at, each against its own server. */
export const SIZES = [
  { name: 'desktop', width: 1280, height: 900, mobile: false, port: 18790, tokenVar: 'E2E_SETUP_TOKEN_DESKTOP' },
  { name: 'phone', width: 390, height: 844, mobile: true, port: 18791, tokenVar: 'E2E_SETUP_TOKEN_PHONE' },
] as const;

/** The changes stream spec's own server. */
export const STREAM = { port: 18792, tokenVar: 'E2E_SETUP_TOKEN_STREAM' } as const;
