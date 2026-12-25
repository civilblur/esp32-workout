/** A series as `SbPointChart` draws it. */
import type { SbChartPoint } from '../../../ds';
import type { ExerciseSeriesReply } from '../../../api/types';
import { weekStart } from '../../../model/days';

export type ChartMetric = 'top' | 'volume' | 'reps';

export function chartPoints(series: ExerciseSeriesReply, metric: ChartMetric, today: string): SbChartPoint[] {
  const monday = weekStart(today);
  return series.points.map((point) => ({
    // Two sessions can share a day.
    key: point.session_id ?? point.day,
    day: point.day,
    value: metric === 'reps' ? point.reps : (metric === 'volume' ? point.volume_g : point.weight_g) / 1000,
    marked: point.best,
    // A month's point is no week's.
    current: series.bucket === 'session' && point.day >= monday,
  }));
}
