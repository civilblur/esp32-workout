# Stats audit (2026-12-24, waiting for the owner's approval)

Owner asked: audit the statistics UX so different metrics can be viewed over different ranges; assume the views,
owner approves before anything changes. Screens: device History (`project/History.dc.html`), web dashboard
(`project/WebDashboard.dc.html`).

## Findings, most severe first

1. No metric or range control on either screen; each chart has its own fixed window (device: this week, 4-week
   average, 12 weeks; web: 52 weeks, weeks 41–52, 8 weeks, last 12 sessions). Nothing can be compared.
2. "Volume per muscle group" has no fixed meaning: device merges groups into 6 (ARMS, LEGS) and shows core volume;
   web shows 8 of the 12 and says core has no volume; per-dumbbell kg and deadlift kg don't add up meaningfully.
3. Weight progression: device points per week, web per session, spaced evenly so gaps in training are hidden.
4. Only weight is plotted: rep progress at the same weight is invisible.
5. Device compares a part week ("this week") with a full 4-week average: Mondays read as a drop.
6. Web: the number column is W51 but the highlighted bar is W52.
7. Web: training days per week shown three times (tile, heat map, days-per-week chart).
8. Device tab is called HISTORY but shows no past sessions; nowhere to see or hide a session.
9. Device header "UPDATED 07:30 · FROM SERVER" repeats the status bar's SYNCED.
10. Device: two small charts on one screen, picker mid-screen applying to half of it.
11. Web captions explain colours and model gaps instead of the layout doing it.

## Assumed stats views (for approval)

- **Per exercise:** top-set weight per session (kg per dumbbell) with its reps on each point, new bests marked.
  Exercise volume (both dumbbells) on the web only.
- **Per muscle group:** sets per week (primary counts 1; secondary shown lighter, not counted), all 12 groups.
- **Overall:** training days per week vs target (heat map + fulfilled weeks); total sets per week on the web.
- **Left out:** estimated 1-rep max, splits by routine or variant.
- **Owner additions:** sessions per exercise in the range; ALL on the device too.
- **Ranges:** device 4W · 12W · 1Y · ALL; web 4W · 12W · 6M · 1Y · ALL. Exercise points per session, muscle points per week.
- **Device controls:** fixed top row: `EXERCISE | MUSCLES` switch, range switch right. Exercise view: exercise picker
  (defaults to the first exercise of the next routine), one full-height chart. Muscles view: 12 rows, last complete
  week vs range average. Last choices remembered. Tab renamed STATS.
- **Web:** one range switch in the header for every chart; small chart per exercise (click to enlarge, hover detail,
  volume); muscle groups as rows of small bars (sets, or volume); consistency = heat map + fulfilled count; session
  log (see and hide sessions) on the web.
- **Spec impact:** graph endpoint takes metric (top set, sets, volume), subject (exercise or group) and range.
