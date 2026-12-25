// `npm run tokens`: writes the two files generated from the token source.
import { writeFileSync } from 'node:fs';
import { renderTokensCss, renderValuesTs } from '../src/ds/tokens/source';

const folder = new URL('../src/ds/tokens/', import.meta.url);
writeFileSync(new URL('tokens.css', folder), renderTokensCss());
writeFileSync(new URL('values.ts', folder), renderValuesTs());
