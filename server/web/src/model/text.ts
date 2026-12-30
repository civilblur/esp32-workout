/**
 * Text a person typed or pasted, cleaned to the server's content rules before it is sent (`protocol/README.md` "Web
 * writes", the records owner's `check_content`): a pasted tab or line break must not get an edit refused.
 */

/** Line breaks other than `\n`: a carriage return (alone or before `\n`) and the Unicode line and paragraph separators. */
const BREAKS = /\r\n?|[\u2028\u2029]/g;
/**
 * What the server refuses besides `\n`: the control characters (Unicode Cc: U+0000–001F, U+007F–009F) and the
 * invisible ones that reorder or hide text (`records/model.rs` `is_invisible`). The joiners U+200C and U+200D stay.
 */
// eslint-disable-next-line no-control-regex -- matching control characters is the point
const REFUSED = /[\u0000-\u0009\u000B-\u001F\u007F-\u009F\u200B\u200E\u200F\u202A-\u202E\u2066-\u2069\uFEFF]/g;

/**
 * `lines`: a multi-line text (an exercise's how-to and note, a routine's note) keeps its line breaks as `\n`; in a
 * one-line text a line break is a space. A tab is a space; anything else the server refuses goes.
 */
export function cleanText(text: string, lines: boolean): string {
  return text
    .replace(BREAKS, lines ? '\n' : ' ')
    .replace(lines ? /\t/g : /[\t\n]/g, ' ')
    .replace(REFUSED, '');
}

/** `cleanText` for a one-line text that may be absent. */
export const cleanLine = (text: string | null): string | null => (text === null ? null : cleanText(text, false));

/** A name as SAVE stores it: cleaned first, then trimmed, so "Bench " and a zero-width space is "Bench". */
export const cleanName = (text: string): string => cleanText(text, false).trim();
