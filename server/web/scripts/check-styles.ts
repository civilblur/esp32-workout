// Two style rules: colours come from the tokens, and only SbScroll scrolls.
const HEX_COLOUR = /#[0-9a-fA-F]{3,8}\b/g;
// A CSS declaration (with the two-value shorthand), a style-object key, or a utility class.
const SCROLL =
  /\boverflow(?:-x|-y|X|Y)?\s*:\s*['"`]?(?:(?:hidden|visible|clip)\s+)?(?:auto|scroll)\b|\boverflow-(?:x-|y-)?(?:auto|scroll)\b/g;

export function findStyleViolations(path: string, text: string): string[] {
  const violations: string[] = [];
  if (!path.startsWith('src/ds/tokens/')) {
    for (const [colour] of text.matchAll(HEX_COLOUR)) violations.push(`${path}: raw colour ${colour}`);
  }
  if (!path.startsWith('src/ds/components/SbScroll/')) {
    for (const [rule] of text.matchAll(SCROLL)) violations.push(`${path}: scrolling outside SbScroll: ${rule}`);
  }
  return violations;
}
