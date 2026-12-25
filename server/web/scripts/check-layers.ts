// Fails an import that points up a layer, and a cycle inside one layer. Components live in one flat folder, so the
// layer is what each examples file declares, not a path.
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import type { SbComponentLayer } from '../src/ds/foundation/layers';

export interface LayerNode {
  component: string;
  layer: SbComponentLayer;
  imports: string[];
}

const RANK: Record<SbComponentLayer, number> = {
  foundation: 0,
  primitives: 1,
  elements: 2,
  shells: 3,
  composites: 4,
  layouts: 5,
};

export function findLayerViolations(nodes: LayerNode[]): string[] {
  const byName = new Map(nodes.map((node) => [node.component, node]));
  const upward: string[] = [];
  for (const node of nodes) {
    for (const name of node.imports) {
      const target = byName.get(name);
      if (target && RANK[target.layer] > RANK[node.layer]) {
        upward.push(`${node.component} (${node.layer}) imports ${name} (${target.layer})`);
      }
    }
  }
  return [...upward, ...findCycles(byName)];
}

/** Depth-first walk over the same-layer imports; each cycle is reported once, from its first name. */
function findCycles(byName: Map<string, LayerNode>): string[] {
  const cycles = new Set<string>();
  const done = new Set<string>();
  const path: string[] = [];

  function visit(node: LayerNode): void {
    const seenAt = path.indexOf(node.component);
    if (seenAt >= 0) {
      const loop = path.slice(seenAt);
      const first = loop.indexOf([...loop].sort()[0]!);
      const ordered = [...loop.slice(first), ...loop.slice(0, first)];
      cycles.add(`cycle: ${[...ordered, ordered[0]].join(' → ')}`);
      return;
    }
    if (done.has(node.component)) return;
    path.push(node.component);
    for (const name of node.imports) {
      const target = byName.get(name);
      if (target && target.layer === node.layer) visit(target);
    }
    path.pop();
    done.add(node.component);
  }

  for (const name of [...byName.keys()].sort()) visit(byName.get(name)!);
  return [...cycles];
}

const LAYER_DECLARATION = /export const layer(?:\s*:\s*SbComponentLayer)?\s*=\s*['"](\w+)['"]/;
// The whole statement, so both the named bindings and the specifier are read; only relative specifiers count.
const RELATIVE_IMPORT = /\b(?:import|export)\b[^'";]*?\(?\s*['"](\.[^'"]*)['"]/g;

export function collectLayerGraph(componentsDir: string): LayerNode[] {
  if (!existsSync(componentsDir)) return [];
  const components = readdirSync(componentsDir, { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .map((entry) => entry.name)
    .sort();
  return components.map((component) => {
    const folder = join(componentsDir, component);
    return {
      component,
      layer: readLayer(folder, component),
      imports: readImports(folder, component, components),
    };
  });
}

function readLayer(folder: string, component: string): SbComponentLayer {
  const examples = join(folder, `${component}.examples.tsx`);
  const layer = existsSync(examples) ? LAYER_DECLARATION.exec(readFileSync(examples, 'utf8'))?.[1] : undefined;
  if (!layer || !Object.hasOwn(RANK, layer)) {
    throw new Error(`${component}: ${component}.examples.tsx must declare \`export const layer\` with a known layer`);
  }
  return layer as SbComponentLayer;
}

/** The components this folder's source files import; tests may render any layer, so they don't count. */
function readImports(folder: string, self: string, components: string[]): string[] {
  const found = new Set<string>();
  for (const file of readdirSync(folder)) {
    if (!/\.tsx?$/.test(file) || /\.test\.tsx?$/.test(file)) continue;
    for (const [statement, specifier] of readFileSync(join(folder, file), 'utf8').matchAll(RELATIVE_IMPORT)) {
      // The foundation holds no component, so nothing imported from it is one, whatever its name.
      if (specifier!.includes('/foundation/')) continue;
      for (const [name] of statement.matchAll(/\bSb[A-Z]\w*/g)) {
        if (name !== self && components.includes(name)) found.add(name);
      }
    }
  }
  return [...found].sort();
}
