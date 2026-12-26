// Three style rules: colours come from the tokens, only SbScroll scrolls, and motion is only for those who want it.
const HEX_COLOUR = /#[0-9a-fA-F]{3,8}\b/g;
// A CSS declaration (with the two-value shorthand), a style-object key, or a utility class.
const SCROLL =
  /\boverflow(?:-x|-y|X|Y)?\s*:\s*['"`]?(?:(?:hidden|visible|clip)\s+)?(?:auto|scroll)\b|\boverflow-(?:x-|y-)?(?:auto|scroll)\b/g;

const MOTION_QUERY = '@media (prefers-reduced-motion: no-preference)';
/** A declaration that moves something: an animation, or a transition of a transform. */
const MOVING =
  /\b(animation(?:-name)?\s*:(?!\s*none\b)[^;}]+|transition(?:-property)?\s*:[^;}]*\b(?:transform|translate|scale|rotate|all)\b[^;}]*)/g;

/**
 * DESIGN-LANGUAGE "Motion": in a style sheet, every declaration that moves something is inside the no-preference
 * query, so reduced motion (or no answer) moves nothing. Keyframes only describe a motion.
 */
function findStrayMotion(path: string, css: string): string[] {
  const text = css.replace(/\/\*[\s\S]*?\*\//g, '');
  const violations: string[] = [];
  // The open blocks' preludes, innermost last; a declaration runs from the last `{`, `;` or `}` to the next.
  const open: string[] = [];
  let start = 0;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (c !== '{' && c !== '}' && c !== ';') continue;
    const piece = text.slice(start, i);
    start = i + 1;
    if (c === '{') {
      open.push(piece.trim());
      continue;
    }
    if (!open.some((block) => block.startsWith('@keyframes')) && !open.includes(MOTION_QUERY)) {
      for (const [found] of piece.matchAll(MOVING)) violations.push(`${path}: motion outside ${MOTION_QUERY}: ${found.trim()}`);
    }
    if (c === '}') open.pop();
  }
  return violations;
}

export function findStyleViolations(path: string, text: string): string[] {
  const violations: string[] = [];
  if (!path.startsWith('src/ds/tokens/')) {
    for (const [colour] of text.matchAll(HEX_COLOUR)) violations.push(`${path}: raw colour ${colour}`);
  }
  if (!path.startsWith('src/ds/components/SbScroll/')) {
    for (const [rule] of text.matchAll(SCROLL)) violations.push(`${path}: scrolling outside SbScroll: ${rule}`);
  }
  if (path.endsWith('.css')) violations.push(...findStrayMotion(path, text));
  return violations;
}
