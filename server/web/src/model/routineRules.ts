/** What an edit leaves of a routine's variants (W23, W24). The given routine is not changed. */
import type { Routine } from './records';

/** Empty variants go; with none left, the variant block goes too. */
export function dropEmptyVariants(r: Routine): Routine {
  const variants = r.variants.filter((items) => items.length > 0);
  const items = variants.length > 0 ? r.items : r.items.filter((item) => item.kind !== 'variant_block');
  return { ...r, items, variants };
}

/** Without the exercise in its items and every variant. */
export function withoutExercise(r: Routine, exerciseId: string): Routine {
  return dropEmptyVariants({
    ...r,
    items: r.items.filter((item) => item.kind !== 'exercise' || item.exerciseId !== exerciseId),
    variants: r.variants.map((items) => items.filter((item) => item.exerciseId !== exerciseId)),
  });
}
