import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { collectLayerGraph, findLayerViolations } from './check-layers';

test('an import of a higher layer is a violation', () => {
  expect(
    findLayerViolations([
      { component: 'SbButton', layer: 'elements', imports: ['SbCard'] },
      { component: 'SbCard', layer: 'shells', imports: ['SbButton'] },
    ]),
  ).toEqual(['SbButton (elements) imports SbCard (shells)']);
});

test('a cycle inside one layer is a violation', () => {
  expect(
    findLayerViolations([
      { component: 'SbB', layer: 'shells', imports: ['SbA'] },
      { component: 'SbA', layer: 'shells', imports: ['SbB'] },
    ]),
  ).toEqual(['cycle: SbA → SbB → SbA']);
});

test('the real component tree has no violations', () => {
  expect(findLayerViolations(collectLayerGraph('src/ds/components'))).toEqual([]);
});

describe('collectLayerGraph', () => {
  let dir: string;
  beforeEach(() => {
    dir = mkdtempSync(join(tmpdir(), 'sb-layers-'));
  });
  afterEach(() => rmSync(dir, { recursive: true, force: true }));

  function component(name: string, files: Record<string, string>) {
    mkdirSync(join(dir, name));
    for (const [file, text] of Object.entries(files)) writeFileSync(join(dir, name, file), text);
  }

  test('a missing folder is an empty tree', () => {
    expect(collectLayerGraph(join(dir, 'none'))).toEqual([]);
  });

  test('reads each layer and the components its files import', () => {
    component('SbIcon', { 'SbIcon.examples.tsx': "export const layer = 'primitives';\n" });
    component('SbBadge', { 'SbBadge.examples.tsx': "export const layer: SbComponentLayer = 'elements';\n" });
    component('SbButton', {
      'SbButton.examples.tsx': "import { SbButton } from './SbButton';\nexport const layer = 'elements' as const;\n",
      'SbButton.tsx': [
        "import { SbIcon } from '../SbIcon';",
        "import type { SbBadgeVariant } from '../SbBadge/SbBadge';",
        "import type { SbSpacing } from '../../foundation/types';",
      ].join('\n'),
      'SbButton.test.tsx': "import { SbCard } from '../SbCard';\n",
    });
    component('SbCard', {
      'SbCard.examples.tsx': "export const layer = 'shells';\n",
      'SbCard.tsx': "import { SbButton } from '../../index';\n",
    });
    expect(collectLayerGraph(dir)).toEqual([
      { component: 'SbBadge', layer: 'elements', imports: [] },
      { component: 'SbButton', layer: 'elements', imports: ['SbBadge', 'SbIcon'] },
      { component: 'SbCard', layer: 'shells', imports: ['SbButton'] },
      { component: 'SbIcon', layer: 'primitives', imports: [] },
    ]);
  });

  test('a name imported from the foundation is not an import of the component of that name', () => {
    component('SbIcon', {
      'SbIcon.examples.tsx': "import type { SbLayer } from '../../foundation/types';\nexport const layer = 'primitives';\n",
    });
    component('SbLayer', { 'SbLayer.examples.tsx': "export const layer = 'composites';\n" });
    expect(findLayerViolations(collectLayerGraph(dir))).toEqual([]);
  });

  test('a component without a known layer is an error, not a pass', () => {
    component('SbBox', { 'SbBox.examples.tsx': "export const layer = 'atoms';\n" });
    expect(() => collectLayerGraph(dir)).toThrow('SbBox');
  });

  test('a component without an examples file is an error', () => {
    component('SbBox', { 'SbBox.tsx': '' });
    expect(() => collectLayerGraph(dir)).toThrow('SbBox');
  });
});
