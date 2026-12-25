/** The framework's layers, lowest first. No imports: `scripts/check-layers.ts` reads this type. */
export const SB_LAYERS = ['foundation', 'primitives', 'elements', 'shells', 'composites', 'layouts'] as const;

export type SbComponentLayer = (typeof SB_LAYERS)[number];
