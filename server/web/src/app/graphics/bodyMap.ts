/**
 * The body map's figures, front and back: the port of `docs/mockups/project/MuscleIcon.dc.html` (its test compares
 * the paths). Compact and blocky, not anatomical.
 */
import type { MuscleGroup } from '../../model/records';

/** `head` and `hips` belong to no group; nothing colours them. */
export type BodyRegion = MuscleGroup | 'head' | 'hips';
export type BodyView = 'front' | 'back';

export const FIGURE_UNITS = 36;

const polygon = (points: string[]) => `M${points.join(' L')} Z `;
const mirror = (points: string[]) =>
  points
    .map((point) => {
      const [x, y] = point.split(',').map(Number);
      return `${FIGURE_UNITS - x!},${y}`;
    })
    .reverse();
/** A left half and its mirror image. */
const pair = (points: string[]) => polygon(points) + polygon(mirror(points));

const head = polygon(['16,0.5', '20,0.5', '21.5,3', '20,5.5', '16,5.5', '14.5,3']);
const shoulders = pair(['7.5,8', '12.5,7', '12,11.5', '7,12']);
const upperArm = pair(['7,12.8', '11.8,12.3', '11.5,17', '7,17']);
const forearms = pair(['6.5,17.8', '11.3,17.8', '10.8,22', '6,22']);
const thigh = pair(['13,24', '17.4,24', '17.2,30', '13.5,30']);
const calves = pair(['13.5,30.8', '17.2,30.8', '17,35.5', '14,35.5']);

/** In painting order. */
export const figures: Record<BodyView, readonly (readonly [BodyRegion, string])[]> = {
  front: [
    ['head', head],
    ['traps', polygon(['15.5,6.2', '20.5,6.2', '23,7.2', '13,7.2'])],
    ['shoulders', shoulders],
    ['chest', pair(['13.2,7.8', '17.5,7.8', '17.5,12', '13,12.5'])],
    ['biceps', upperArm],
    ['forearms', forearms],
    ['core', polygon(['13.5,13.2', '22.5,13.2', '21.8,19.2', '14.2,19.2'])],
    ['hips', polygon(['14.2,20', '21.8,20', '22.6,23.2', '13.4,23.2'])],
    ['quads', thigh],
    ['calves', calves],
  ],
  back: [
    ['head', head],
    ['traps', polygon(['15,6.2', '21,6.2', '23.5,7.6', '19.2,11.5', '16.8,11.5', '12.5,7.6'])],
    ['shoulders', shoulders],
    ['back', polygon(['13,8.6', '16.5,12.3', '19.5,12.3', '23,8.6', '22.4,17.5', '18,19.5', '13.6,17.5'])],
    ['triceps', upperArm],
    ['forearms', forearms],
    ['glutes', polygon(['13.8,20.2', '22.2,20.2', '22.8,23.2', '13.2,23.2'])],
    ['hamstrings', thigh],
    ['calves', calves],
  ],
};

/** The groups whose `auto` view is the back. */
export const BACK_GROUPS: readonly MuscleGroup[] = ['back', 'traps', 'triceps', 'glutes', 'hamstrings', 'calves'];
