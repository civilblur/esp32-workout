#!/usr/bin/env node
// Writes the muscle map and the exercise pictures as vector data from the mockups' own drawing code:
//   docs/mockups/project/MuscleIcon.dc.html       -> components/exercises/src/model/muscle_map.inc
//   docs/mockups/project/ExercisePicture.dc.html  -> components/exercises/src/model/exercise_pictures.inc
// Run it (from anywhere) after one of those two mockups changes, and commit the .inc files. It fails on a colour it
// can't map to an ink or a path command it doesn't know. Node, no packages.
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const firmware = join(dirname(fileURLToPath(import.meta.url)), '..');
const mockups = join(firmware, '..', 'docs', 'mockups', 'project');
const outputs = join(firmware, 'components', 'exercises', 'src', 'model');

const fail = (why) => {
  console.error(`make_pictures: ${why}`);
  process.exit(1);
};

// The mockup's component class and its data-props.
function loadMockup(name) {
  const html = readFileSync(join(mockups, name), 'utf8');
  const script = html.match(/<script type="text\/x-dc"[^>]*data-props='([^']*)'[^>]*>([\s\S]*?)<\/script>/);
  if (!script) fail(`${name}: no text/x-dc script`);
  class DCLogic {
    constructor(props) {
      this.props = props;
    }
  }
  const Component = new Function('DCLogic', `${script[2]}\nreturn Component;`)(DCLogic);
  return { props: JSON.parse(script[1]), render: (props) => new Component(props).renderVals() };
}

// ---- SVG paths ----

const ARGS = { M: 2, L: 2, H: 1, V: 1, Q: 4, A: 7, a: 7, Z: 0 };
const QUADRATIC_SEGMENTS = 8;
const ARC_STEP = (15 * Math.PI) / 180;

// An arc's points after its start, one every 15 degrees (SVG 1.1 F.6: endpoints to centre).
function flattenArc([x1, y1], rx, ry, rotation, large, sweep, [x2, y2]) {
  if (rotation !== 0 || rx !== ry) fail(`an arc that is not circular (${rx} ${ry} ${rotation})`);
  const dx = (x1 - x2) / 2;
  const dy = (y1 - y2) / 2;
  const half2 = dx * dx + dy * dy;
  if (half2 === 0) return [];
  const r = Math.max(rx, Math.sqrt(half2));
  const scale = (large === sweep ? -1 : 1) * Math.sqrt(Math.max(0, (r * r - half2) / half2));
  const cx = (x1 + x2) / 2 + scale * dy;
  const cy = (y1 + y2) / 2 - scale * dx;
  const from = Math.atan2(y1 - cy, x1 - cx);
  let turn = Math.atan2(y2 - cy, x2 - cx) - from;
  if (sweep && turn < 0) turn += 2 * Math.PI;
  if (!sweep && turn > 0) turn -= 2 * Math.PI;
  const steps = Math.max(1, Math.ceil(Math.abs(turn) / ARC_STEP - 1e-6));
  const points = [];
  for (let i = 1; i < steps; i += 1) {
    const angle = from + (turn * i) / steps;
    points.push([cx + r * Math.cos(angle), cy + r * Math.sin(angle)]);
  }
  points.push([x2, y2]);
  return points;
}

// The subpaths of a path, as polylines: [{points, isClosed}].
function flattenPath(d) {
  const tokens = d.match(/[A-Za-z]|-?(\d+(\.\d*)?|\.\d+)(e-?\d+)?/g) ?? [];
  const paths = [];
  let at = [0, 0];
  let path = null;
  let command = '';
  let i = 0;
  const lineTo = (point) => {
    if (!path) paths.push((path = { points: [at], isClosed: false }));
    path.points.push(point);
    at = point;
  };
  while (i < tokens.length) {
    if (/^[A-Za-z]$/.test(tokens[i])) command = tokens[i++];
    else if (command === 'Z' || command === '') fail(`a number without a command in "${d}"`);
    if (!(command in ARGS)) fail(`unknown path command "${command}" in "${d}"`);
    const args = tokens.slice(i, i + ARGS[command]).map(Number);
    if (args.length !== ARGS[command] || args.some(Number.isNaN)) fail(`"${command}" lacks numbers in "${d}"`);
    i += ARGS[command];
    if (command === 'M') {
      at = args;
      paths.push((path = { points: [at], isClosed: false }));
      command = 'L';
    } else if (command === 'L') {
      lineTo(args);
    } else if (command === 'H') {
      lineTo([args[0], at[1]]);
    } else if (command === 'V') {
      lineTo([at[0], args[0]]);
    } else if (command === 'Q') {
      const [start, [cx, cy, x, y]] = [at, args];
      for (let k = 1; k <= QUADRATIC_SEGMENTS; k += 1) {
        const t = k / QUADRATIC_SEGMENTS;
        const mix = (a, b, c) => (1 - t) * (1 - t) * a + 2 * (1 - t) * t * b + t * t * c;
        lineTo([mix(start[0], cx, x), mix(start[1], cy, y)]);
      }
    } else if (command === 'A' || command === 'a') {
      const [rx, ry, rotation, large, sweep, x, y] = args;
      const end = command === 'a' ? [at[0] + x, at[1] + y] : [x, y];
      for (const point of flattenArc(at, rx, ry, rotation, large, sweep, end)) lineTo(point);
    } else {
      path.isClosed = true;
      at = path.points[0];
      path = null;
    }
  }
  // In tenths of a unit, without repeated points; a path that ends where it began is closed.
  return paths.flatMap(({ points, isClosed }) => {
    const same = (a, b) => a[0] === b[0] && a[1] === b[1];
    const tenths = points
      .map(([x, y]) => [Math.round(x * 10), Math.round(y * 10)])
      .filter((p, k, all) => k === 0 || !same(p, all[k - 1]));
    if (tenths.length > 2 && same(tenths[0], tenths.at(-1))) {
      tenths.pop();
      isClosed = true;
    }
    return tenths.length < 2 ? [] : [{ points: tenths, isClosed }];
  });
}

// A square cap is half the line's width more at each end; the device draws butt ends, so the path gets longer.
function squareEnds(points, by) {
  const stretch = (end, next) => {
    const length = Math.hypot(end[0] - next[0], end[1] - next[1]);
    return end.map((v, k) => Math.round(v + ((v - next[k]) * by) / length));
  };
  const [first, last] = [stretch(points[0], points[1]), stretch(points.at(-1), points.at(-2))];
  points[0] = first;
  points[points.length - 1] = last;
}

// ---- Triangles ----

const cross = (a, b, c) => (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);

// Ear clipping of a simple polygon: index triples.
function triangulate(points) {
  const area = points.reduce((sum, p, k) => sum + cross([0, 0], p, points[(k + 1) % points.length]), 0);
  const turn = Math.sign(area);
  if (turn === 0) return [];
  const left = points.map((_, k) => k);
  const triangles = [];
  const inside = (p, a, b, c) => cross(a, b, p) * turn >= 0 && cross(b, c, p) * turn >= 0 && cross(c, a, p) * turn >= 0;
  while (left.length >= 3) {
    const found = left.findIndex((index, k) => {
      const [a, b, c] = [left.at(k - 1), index, left[(k + 1) % left.length]];
      const bend = cross(points[a], points[b], points[c]) * turn;
      if (bend < 0) return false;
      return bend === 0 || !left.some((o) => ![a, b, c].includes(o) && inside(points[o], points[a], points[b], points[c]));
    });
    if (found < 0) fail(`cannot triangulate ${JSON.stringify(points)}`);
    const [a, b, c] = [left.at(found - 1), left[found], left[(found + 1) % left.length]];
    if (cross(points[a], points[b], points[c]) !== 0) triangles.push([a, b, c]);
    left.splice(found, 1);
  }
  return triangles;
}

// ---- Writing ----

const HEADER = (mockup) =>
  `// Generated by firmware/tools/make_pictures.mjs from docs/mockups/project/${mockup}; do not edit.\n` +
  '// clang-format off\n';

// A table of `items` as C++ text, wrapped to the line width.
function table(declaration, items) {
  const lines = [''];
  for (const item of items) {
    if (lines.at(-1) && lines.at(-1).length + item.length > 116) lines.push('');
    lines[lines.length - 1] += `${item},`;
  }
  return `${declaration}[] = {\n${lines.map((line) => `  ${line}`).join('\n')}\n};\n`;
}

const pointItem = ([x, y]) => `{${x},${y}}`;
const triangleItem = ([a, b, c]) => `{${a},${b},${c}}`;

// ---- The muscle map ----

function makeMuscleMap() {
  const mockup = 'MuscleIcon.dc.html';
  const { render } = loadMockup(mockup);
  // The script's group keys: the front view's, then the back view's. "abs" is the protocol's "core".
  const groups = ['chest', 'abs', 'biceps', 'quads', 'shoulders', 'forearms', 'back', 'traps', 'triceps', 'glutes',
    'hamstrings', 'calves'];
  const bare = render({ primary: '', secondary: '', view: 'both', theme: 'dark' });
  // A layer's group is the one that fills it (head and hips: none).
  const owners = { front: [], back: [] };
  for (const group of groups) {
    const lit = render({ primary: group, secondary: '', view: 'both', theme: 'dark' });
    for (const side of ['front', 'back']) {
      lit[side].forEach((layer, k) => {
        if (layer.fill !== 'none') owners[side][k] = group === 'abs' ? 'core' : group;
      });
    }
  }
  let text = HEADER(mockup);
  for (const [side, name] of [['front', 'Front'], ['back', 'Back']]) {
    const points = [];
    const triangles = [];
    const parts = [];
    bare[side].forEach((layer, k) => {
      for (const path of flattenPath(layer.d)) {
        const own = triangulate(path.points);
        const group = owners[side][k] ? `MuscleGroup::${owners[side][k]}` : 'std::nullopt';
        parts.push(`{${group},${points.length},${path.points.length},${triangles.length},${own.length}}`);
        points.push(...path.points);
        triangles.push(...own);
      }
    });
    text += table(`constexpr ui_kit::VectorPoint k${name}Points`, points.map(pointItem));
    text += table(`constexpr std::array<uint16_t, 3> k${name}Triangles`, triangles.map(triangleItem));
    text += table(`constexpr MapPart k${name}Parts`, parts);
  }
  writeFileSync(join(outputs, 'muscle_map.inc'), text);
}

// ---- The exercise pictures ----

function makePictures() {
  const mockup = 'ExercisePicture.dc.html';
  const { props, render } = loadMockup(mockup);
  const keys = props.exercise.options;
  let text = HEADER(mockup);
  const entries = [];
  for (const key of keys) {
    const { c, layers } = render({ exercise: key, theme: 'dark' });
    const inks = new Map([['none', 'none'], [c.bg, 'background'], [c.fg, 'text'], [c.ghost, 'ghost'], [c.line, 'line'],
      [c.accent, 'accent'], [c.accentFill, 'accent_fill'], [c.grid, 'grid']]);
    const ink = (colour) => inks.get(colour) ?? fail(`${key}: unknown colour "${colour}"`);
    const points = [];
    const triangles = [];
    const shapes = [];
    for (const layer of layers) {
      const fill = ink(layer.fill);
      const stroke = ink(layer.stroke);
      const width = Math.round(Number(layer.w) * 10);
      const [on, off] = layer.dash === 'none' ? [0, 0] : layer.dash.split(' ').map((v) => Math.round(Number(v) * 10));
      for (const path of flattenPath(layer.d)) {
        if (layer.cap === 'square' && !path.isClosed) squareEnds(path.points, width / 2);
        const own = fill === 'none' ? [] : triangulate(path.points);
        const filled = own.length ? fill : 'none';
        if (filled === 'none' && stroke === 'none') continue;
        shapes.push(`{${points.length},${path.points.length},${triangles.length},${own.length},${path.isClosed},` +
          `Ink::${filled},Ink::${stroke},0,0,${stroke === 'none' ? 0 : width},${on},${off},${layer.cap === 'round'}}`);
        points.push(...path.points);
        triangles.push(...own);
      }
    }
    const name = key.split('-').map((part) => part[0].toUpperCase() + part.slice(1)).join('');
    text += `\n// ${key}\n`;
    text += table(`constexpr ui_kit::VectorPoint k${name}Points`, points.map(pointItem));
    text += table(`constexpr std::array<uint16_t, 3> k${name}Triangles`, triangles.map(triangleItem));
    text += table(`constexpr ui_kit::VectorShape k${name}Shapes`, shapes);
    entries.push(`{"${key}",{120,k${name}Points,k${name}Triangles,k${name}Shapes}}`);
  }
  text += `\n${table('constexpr PictureEntry kPictures', entries)}`;
  writeFileSync(join(outputs, 'exercise_pictures.inc'), text.replaceAll('Ink::', 'ui_kit::Ink::'));
}

makeMuscleMap();
makePictures();
