/**
 * The exercise pictures: the port of `docs/mockups/project/ExercisePicture.dc.html` (its test compares every layer).
 * Wireframe, 120 × 120 units, floor at 113; a dashed start pose, an accent end pose, the weight as a target. Side
 * view; sideways moves and shrugs from the front or the feet end. Still drawings: nothing moves (owner).
 */

/** The mockup's colour names; `ExercisePicture` gives each its token. */
export type Paint = 'none' | 'bg' | 'fg' | 'line' | 'accent' | 'accentFill' | 'grid' | 'ghost';

export interface Layer {
  d: string;
  fill: Paint;
  stroke: Paint;
  w: number;
  dash: string;
  cap: 'butt' | 'round' | 'square';
}

export const PICTURE_UNITS = 120;

type Point = [number, number];
type Arc = [Point, Point, Point];

interface SidePose {
  head: Point;
  sh: Point;
  hip: Point;
  knee: Point;
  ank: Point;
  elb: Point;
  wr: Point;
  /** Where the foot points; unset: flat, forward; `null`: no foot. */
  toe?: Point | null;
}

interface Arm {
  elb: Point;
  wr: Point;
}

interface FrontBase {
  head: Point;
  shL: Point;
  shR: Point;
  hipL: Point;
  hipR: Point;
  kneeL: Point;
  kneeR: Point;
  ankL: Point;
  ankR: Point;
  /** The outline; unset: a taper from the shoulders to the hips. */
  torso?: Point[];
}

type FrontPose = FrontBase & { L: Arm; R: Arm };

const r1 = (v: number) => Math.round(v * 10) / 10;
const seg = (a: Point, b: Point) => `M${r1(a[0])} ${r1(a[1])}L${r1(b[0])} ${r1(b[1])}`;
const poly = (points: Point[]) => `M${points.map((q) => `${r1(q[0])} ${r1(q[1])}`).join('L')}Z`;
const circle = (x: number, y: number, r: number) =>
  `M${r1(x - r)} ${r1(y)}a${r} ${r} 0 1 0 ${2 * r} 0a${r} ${r} 0 1 0 ${-2 * r} 0`;
const hexagon = (x: number, y: number, r: number) =>
  poly(
    [0, 60, 120, 180, 240, 300].map((a) => [
      x + r * Math.cos((a * Math.PI) / 180),
      y + r * Math.sin((a * Math.PI) / 180),
    ]),
  );
const diamond = ([x, y]: Point) =>
  poly([
    [x, y - 2.5],
    [x + 2.5, y],
    [x, y + 2.5],
    [x - 2.5, y],
  ]);

/** A tapered plate from `a` to `b`, `wa` wide at `a` and `wb` at `b`. */
const plate = (a: Point, b: Point, wa: number, wb: number) => {
  const dx = b[0] - a[0];
  const dy = b[1] - a[1];
  const length = Math.hypot(dx, dy);
  const nx = -dy / length;
  const ny = dx / length;
  return poly([
    [a[0] + (nx * wa) / 2, a[1] + (ny * wa) / 2],
    [b[0] + (nx * wb) / 2, b[1] + (ny * wb) / 2],
    [b[0] - (nx * wb) / 2, b[1] - (ny * wb) / 2],
    [a[0] - (nx * wa) / 2, a[1] - (ny * wa) / 2],
  ]);
};

const layer = (d: string, style: Partial<Omit<Layer, 'd'>>): Layer => ({
  d,
  fill: 'none',
  stroke: 'none',
  w: 0,
  dash: 'none',
  cap: 'butt',
  ...style,
});

const ghost = { stroke: 'ghost', w: 1.5, dash: '3 2' } as const;
const solid = { fill: 'accentFill', stroke: 'accent', w: 1.5 } as const;
const limb = { stroke: 'accent', w: 2.5, cap: 'square' } as const;
const joint = { fill: 'bg', stroke: 'accent', w: 1.2 } as const;
const line = { stroke: 'line', w: 1 } as const;

/** Grid, corner brackets, floor and ticks. */
function frame(): Layer[] {
  let grid = '';
  for (let v = 10; v < PICTURE_UNITS; v += 10) grid += `M${v} 8V112M8 ${v}H112`;
  let ticks = '';
  for (let v = 12; v <= 108; v += 8) ticks += `M${v} 113V${v % 24 === 12 ? 117 : 115}`;
  return [
    layer(grid, { stroke: 'grid', w: 0.5 }),
    layer('M4 14V4H14M106 4H116V14M116 106V116H106M14 116H4V106', { stroke: 'accent', w: 1.5 }),
    layer('M12 113H108', line),
    layer(ticks, line),
  ];
}

/** The weight where the move ends: ring, centre dot, crosshair ticks. */
function target([x, y]: Point): Layer[] {
  const cross =
    `M${x - 10} ${y}H${x - 7}M${x + 7} ${y}H${x + 10}` + `M${x} ${y - 10}V${y - 7}M${x} ${y + 7}V${y + 10}`;
  return [
    layer(cross, { stroke: 'fg', w: 1 }),
    layer(circle(x, y, 6), { fill: 'bg', stroke: 'fg', w: 2 }),
    layer(circle(x, y, 1.5), { fill: 'fg' }),
  ];
}

/** The movement: a dotted arc with its arrowhead. */
function arrow(from: Point, control: Point, end: Point): Layer[] {
  const dx = end[0] - control[0];
  const dy = end[1] - control[1];
  const length = Math.hypot(dx, dy);
  const ux = dx / length;
  const uy = dy / length;
  const head =
    `M${r1(end[0] - ux * 4 - uy * 3)} ${r1(end[1] - uy * 4 + ux * 3)}L${end[0]} ${end[1]}` +
    `L${r1(end[0] - ux * 4 + uy * 3)} ${r1(end[1] - uy * 4 - ux * 3)}`;
  return [
    layer(`M${from[0]} ${from[1]}Q${control[0]} ${control[1]} ${end[0]} ${end[1]}`, {
      stroke: 'accent',
      w: 1,
      dash: '1 3',
      cap: 'round',
    }),
    layer(head, { stroke: 'accent', w: 1.5 }),
  ];
}

/** From just right of the start weight to just right of the end weight. */
const autoArc = (a: Point, b: Point): Arc => [
  [a[0] + 7, a[1]],
  [Math.max(a[0], b[0]) + 14, (a[1] + b[1]) / 2],
  [b[0] + 7, b[1]],
];

const held = (p: SidePose): Point => [p.wr[0], p.wr[1] + 3];
const torso = (p: SidePose) => plate(p.sh, p.hip, 12, 8);
const joints = (p: SidePose) => [p.sh, p.elb, p.hip, p.knee, p.ank].map(diamond).join('');

/** `wa`, `wb`: the start and end weight (unset: at the wrists; `null`: bodyweight); `under`: the bench. */
function side(
  a: SidePose,
  b: SidePose,
  o: { wa?: Point | null; wb?: Point | null; arc?: Arc; under?: Layer[] } = {},
): Layer[] {
  const limbs = (p: SidePose) =>
    [
      seg(p.sh, p.elb),
      seg(p.elb, p.wr),
      seg(p.hip, p.knee),
      seg(p.knee, p.ank),
      p.toe === null ? '' : seg(p.ank, p.toe ?? [p.ank[0] + 9, p.ank[1]]),
    ].join('');
  const wa = o.wa === undefined ? held(a) : o.wa;
  const wb = o.wb === undefined ? held(b) : o.wb;
  return [
    ...frame(),
    ...(o.under ?? []),
    layer(limbs(a), ghost),
    layer(torso(a), ghost),
    layer(hexagon(a.head[0], a.head[1], 7), ghost),
    ...(wa ? [layer(circle(wa[0], wa[1], 6), ghost)] : []),
    // Without a weight the move names its own arc.
    ...arrow(...(o.arc ?? autoArc(wa!, wb!))),
    layer(torso(b), solid),
    layer(limbs(b), limb),
    layer(hexagon(b.head[0], b.head[1], 7), solid),
    layer(joints(b), joint),
    ...(wb ? target(wb) : []),
  ];
}

/** The first three drawings of the mockup: the dashed pose lies under the arc, and the arc hangs off the wrists. */
function wire(a: SidePose, b: SidePose): Layer[] {
  const limbs = (p: SidePose) =>
    seg(p.sh, p.elb) +
    seg(p.elb, p.wr) +
    seg(p.hip, p.knee) +
    seg(p.knee, p.ank) +
    seg(p.ank, [p.ank[0] + 9, p.ank[1]]);
  const wa = held(a);
  const wb = held(b);
  return [
    ...frame(),
    layer(limbs(a), ghost),
    layer(torso(a), ghost),
    layer(hexagon(a.head[0], a.head[1], 7), ghost),
    layer(circle(wa[0], wa[1], 6), ghost),
    // Its control point stays level with the wrists, not the weights.
    ...arrow([wa[0] + 7, wa[1]], [Math.max(a.wr[0], b.wr[0]) + 14, (a.wr[1] + b.wr[1]) / 2], [wb[0] + 7, wb[1]]),
    layer(torso(b), solid),
    layer(limbs(b), limb),
    layer(hexagon(b.head[0], b.head[1], 7), solid),
    layer(joints(b), joint),
    ...target(wb),
  ];
}

/** Both arms, both legs. `wa`, `wb`: the start and end weights. */
function front(a: FrontPose, b: FrontPose, o: { wa: Point[]; wb: Point[]; arcs: Arc[] }): Layer[] {
  const outline = (p: FrontPose) =>
    poly(
      p.torso ?? [
        [p.shL[0] - 2, p.shL[1] - 2],
        [p.shR[0] + 2, p.shR[1] - 2],
        [p.hipR[0] + 1, p.hipR[1] + 1],
        [p.hipL[0] - 1, p.hipL[1] + 1],
      ],
    );
  const arms = (p: FrontPose) => seg(p.shL, p.L.elb) + seg(p.L.elb, p.L.wr) + seg(p.shR, p.R.elb) + seg(p.R.elb, p.R.wr);
  const legs = (p: FrontPose) =>
    seg(p.hipL, p.kneeL) +
    seg(p.kneeL, p.ankL) +
    seg(p.hipR, p.kneeR) +
    seg(p.kneeR, p.ankR) +
    seg(p.ankL, [p.ankL[0] - 5, p.ankL[1]]) +
    seg(p.ankR, [p.ankR[0] + 5, p.ankR[1]]);
  return [
    ...frame(),
    layer(arms(a) + legs(a), ghost),
    layer(outline(a), ghost),
    layer(hexagon(a.head[0], a.head[1], 7), ghost),
    ...o.wa.map((w) => layer(circle(w[0], w[1], 6), ghost)),
    ...o.arcs.flatMap((arc) => arrow(...arc)),
    layer(outline(b), solid),
    layer(arms(b) + legs(b), limb),
    layer(hexagon(b.head[0], b.head[1], 7), solid),
    layer([b.shL, b.shR, b.L.elb, b.R.elb, b.kneeL, b.kneeR].map(diamond).join(''), joint),
    ...o.wb.flatMap(target),
  ];
}

const mirror = ([x, y]: Point): Point => [PICTURE_UNITS - x, y];
const mirrorArc = (arc: Arc): Arc => [mirror(arc[0]), mirror(arc[1]), mirror(arc[2])];
/** A symmetric front pose from its left arm. */
const sym = (base: FrontBase, arm: Arm): FrontPose => ({
  ...base,
  L: arm,
  R: { elb: mirror(arm.elb), wr: mirror(arm.wr) },
});

// Standing, from the side; an exercise gives its arms.
const stand: Omit<SidePose, 'elb' | 'wr'> = { head: [55, 27], sh: [56, 40], hip: [54, 70], knee: [56, 91], ank: [54, 112] };
// Lying on the flat bench, feet on the floor.
const flatLie: Omit<SidePose, 'elb' | 'wr'> = { head: [23, 91], sh: [36, 91], hip: [66, 91], knee: [86, 91], ank: [88, 112] };
// Lying on the decline bench, shins hooked under the roller.
const declineLie: Omit<SidePose, 'elb' | 'wr'> = {
  head: [28, 87],
  sh: [41, 84],
  hip: [70, 76],
  knee: [88, 66],
  ank: [95, 86],
  toe: null,
};
// Bent over at the hips, back near flat, knees soft.
const bentSide: Omit<SidePose, 'elb' | 'wr'> = { head: [77, 47], sh: [66, 54], hip: [38, 70], knee: [51, 90], ank: [48, 112] };
const standFront: FrontBase = {
  head: [60, 27],
  shL: [48, 40],
  shR: [72, 40],
  hipL: [53, 70],
  hipR: [67, 70],
  kneeL: [52, 91],
  kneeR: [68, 91],
  ankL: [51, 112],
  ankR: [69, 112],
};
// Bent over toward the viewer, foreshortened.
const bentFront: FrontBase = {
  head: [60, 61],
  shL: [48, 60],
  shR: [72, 60],
  hipL: [53, 74],
  hipR: [67, 74],
  kneeL: [51, 93],
  kneeR: [69, 93],
  ankL: [52, 112],
  ankR: [68, 112],
  torso: [
    [46, 58],
    [74, 58],
    [68, 75],
    [52, 75],
  ],
};
// Seated on the floor, leaning back, knees up.
const seatFront: FrontBase = {
  head: [60, 67],
  shL: [50, 80],
  shR: [70, 80],
  hipL: [54, 106],
  hipR: [66, 106],
  kneeL: [47, 95],
  kneeR: [73, 95],
  ankL: [44, 111],
  ankR: [76, 111],
};

const flatBench = () => [layer('M14 97H80', line), layer('M20 97V113M74 97V113', line)];
const declineBench = () => [
  layer('M16 98L84 80', line),
  layer('M24 96V113M78 82V113', line),
  layer(circle(98, 90, 3), line),
];

/** From the feet: the torso end-on on the bench, the arms from wide and low to together above the chest. */
function declineFly(): Layer[] {
  const shL: Point = [46, 74];
  const shR: Point = [74, 74];
  const a = { L: { elb: [30, 79], wr: [17, 85] }, R: { elb: [90, 79], wr: [103, 85] } } satisfies Record<string, Arm>;
  const b = { L: { elb: [49, 58], wr: [55, 45] }, R: { elb: [71, 58], wr: [65, 45] } } satisfies Record<string, Arm>;
  const arms = (q: { L: Arm; R: Arm }) =>
    seg(shL, q.L.elb) + seg(q.L.elb, q.L.wr) + seg(shR, q.R.elb) + seg(q.R.elb, q.R.wr);
  return [
    ...frame(),
    layer(
      poly([
        [44, 87],
        [76, 87],
        [76, 93],
        [44, 93],
      ]),
      line,
    ),
    layer('M49 93V113M71 93V113', line),
    layer(arms(a), ghost),
    layer(circle(17, 88, 6), ghost),
    layer(circle(103, 88, 6), ghost),
    ...arrow([17, 81], [16, 44], [51, 41]),
    ...arrow([103, 81], [104, 44], [69, 41]),
    layer(hexagon(60, 64, 7), solid),
    layer(
      poly([
        [43, 86],
        [77, 86],
        [75, 73],
        [45, 73],
      ]),
      solid,
    ),
    layer(arms(b), limb),
    layer([shL, shR, b.L.elb, b.R.elb].map(diamond).join(''), joint),
    ...target([54, 41]),
    ...target([66, 41]),
  ];
}

const calfArc: Arc = [
  [47, 111],
  [39, 107],
  [48, 101],
];
const lateralArc: Arc = [
  [38, 78],
  [16, 76],
  [14, 56],
];
const shrugArc: Arc = [
  [39, 42],
  [35, 38],
  [39, 33],
];
const reverseArc: Arc = [
  [37, 98],
  [14, 96],
  [14, 71],
];

/** By the seed records' `picture` slug. */
const drawings: Record<string, () => Layer[]> = {
  deadlifts: () =>
    wire(
      { head: [81, 53], sh: [72, 60], hip: [44, 74], knee: [60, 90], ank: [54, 112], elb: [72, 76], wr: [72, 91] },
      { ...stand, elb: [56, 56], wr: [56, 71] },
    ),
  'shoulder-press': () => wire({ ...stand, elb: [63, 54], wr: [69, 41] }, { ...stand, elb: [63, 25], wr: [68, 11] }),
  'biceps-curls': () => wire({ ...stand, elb: [57, 56], wr: [58, 71] }, { ...stand, elb: [57, 56], wr: [70, 46] }),
  'decline-fly': declineFly,
  'front-squats': () =>
    side(
      { ...stand, elb: [72, 42], wr: [73, 28] },
      { head: [55, 50], sh: [52, 63], hip: [46, 92], knee: [66, 95], ank: [54, 112], elb: [68, 65], wr: [69, 51] },
      { wa: [73, 31], wb: [69, 54] },
    ),
  'bench-press': () =>
    side(
      { ...flatLie, elb: [40, 106], wr: [42, 91] },
      { ...flatLie, elb: [37, 75], wr: [38, 60] },
      { under: flatBench(), wa: [42, 85], wb: [38, 57] },
    ),
  'bent-over-rows': () =>
    side(
      { ...bentSide, elb: [66, 70], wr: [66, 85] },
      { ...bentSide, elb: [52, 51], wr: [58, 65] },
      {
        arc: [
          [73, 88],
          [76, 74],
          [66, 68],
        ],
      },
    ),
  'calf-raises': () =>
    side(
      { ...stand, elb: [56, 56], wr: [56, 71] },
      { head: [55, 20], sh: [56, 33], hip: [54, 63], knee: [56, 84], ank: [56, 105], toe: [63, 112], elb: [56, 49], wr: [56, 64] },
      { arc: calfArc },
    ),
  'lateral-raises': () =>
    front(sym(standFront, { elb: [46, 56], wr: [45, 71] }), sym(standFront, { elb: [32, 41], wr: [17, 43] }), {
      wa: [[45, 74], mirror([45, 74])],
      wb: [[17, 46], mirror([17, 46])],
      arcs: [lateralArc, mirrorArc(lateralArc)],
    }),
  'sit-ups': () =>
    side(
      { head: [19, 106], sh: [32, 106], hip: [62, 106], knee: [78, 92], ank: [92, 110], toe: [100, 112], elb: [46, 100], wr: [33, 98] },
      { head: [47, 66], sh: [52, 78], hip: [62, 106], knee: [78, 92], ank: [92, 110], toe: [100, 112], elb: [62, 89], wr: [60, 76] },
      {
        wa: null,
        wb: null,
        arc: [
          [20, 96],
          [22, 66],
          [37, 63],
        ],
      },
    ),
  shrugs: () =>
    front(
      sym(standFront, { elb: [46, 56], wr: [45, 71] }),
      sym(
        {
          ...standFront,
          shL: [48, 33],
          shR: [72, 33],
          torso: [
            [45, 31],
            [75, 31],
            [68, 71],
            [52, 71],
          ],
        },
        { elb: [46, 49], wr: [45, 64] },
      ),
      {
        wa: [[45, 74], mirror([45, 74])],
        wb: [[45, 67], mirror([45, 67])],
        arcs: [shrugArc, mirrorArc(shrugArc)],
      },
    ),
  'russian-twists': () =>
    front(
      { ...seatFront, L: { elb: mirror([80, 85]), wr: mirror([86, 89]) }, R: { elb: mirror([66, 88]), wr: mirror([83, 90]) } },
      { ...seatFront, L: { elb: [66, 88], wr: [83, 90] }, R: { elb: [80, 85], wr: [86, 89] } },
      {
        wa: [mirror([89, 88])],
        wb: [[89, 88]],
        arcs: [
          [
            [36, 97],
            [60, 110],
            [83, 97],
          ],
        ],
      },
    ),
  'decline-press': () =>
    side(
      { ...declineLie, elb: [43, 99], wr: [46, 85] },
      { ...declineLie, elb: [42, 68], wr: [43, 53] },
      { under: declineBench(), wa: [46, 81], wb: [43, 50] },
    ),
  'reverse-raises': () =>
    front(sym(bentFront, { elb: [46, 76], wr: [44, 91] }), sym(bentFront, { elb: [33, 58], wr: [18, 57] }), {
      wa: [[44, 94], mirror([44, 94])],
      wb: [[18, 60], mirror([18, 60])],
      arcs: [reverseArc, mirrorArc(reverseArc)],
    }),
  'skull-crushers': () =>
    side(
      { ...flatLie, elb: [33, 76], wr: [19, 78] },
      { ...flatLie, elb: [33, 76], wr: [32, 61] },
      {
        under: flatBench(),
        wa: [19, 78],
        wb: [32, 58],
        arc: [
          [12, 71],
          [12, 53],
          [22, 52],
        ],
      },
    ),
};

export const PICTURE_SLUGS: readonly string[] = Object.keys(drawings);

/** `null` for a slug without a drawing. */
export function pictureLayers(slug: string): Layer[] | null {
  return Object.hasOwn(drawings, slug) ? drawings[slug]!() : null;
}
