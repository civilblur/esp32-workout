/** The two window sizes the walk is done at, each against its own server. */
export const SIZES = [
  { name: 'desktop', width: 1280, height: 900, mobile: false, port: 18790, tokenVar: 'E2E_SETUP_TOKEN_DESKTOP' },
  { name: 'phone', width: 390, height: 844, mobile: true, port: 18791, tokenVar: 'E2E_SETUP_TOKEN_PHONE' },
] as const;

/** The changes stream spec's own server. */
export const STREAM = { port: 18792, tokenVar: 'E2E_SETUP_TOKEN_STREAM' } as const;

/** The Home Assistant screens spec's own server, and the four widths it draws them at. */
export const HA = {
  port: 18793,
  tokenVar: 'E2E_SETUP_TOKEN_HA',
  sizes: [
    { width: 390, height: 844, mobile: true },
    { width: 768, height: 1024, mobile: true },
    { width: 1024, height: 768, mobile: false },
    { width: 1280, height: 900, mobile: false },
  ],
} as const;

/** The MCP token walk's own server (plan 2 Task 12), and the two widths it is walked at. */
export const MCP = {
  port: 18794,
  tokenVar: 'E2E_SETUP_TOKEN_MCP',
  sizes: [
    { width: 1280, height: 900, mobile: false },
    { width: 390, height: 844, mobile: true },
  ],
} as const;
