/** The signed-in app: the shell with its navigation, and the page of the address. */
import { useCallback, useEffect, useLayoutEffect, useRef, useState, useSyncExternalStore } from 'react';

import {
  SbAppShell,
  SbBox,
  SbButton,
  SbConfirm,
  SbDivider,
  SbPage,
  SbText,
  useSbFits,
  useSbWidth,
  type SbNavItem,
  type SbPill,
} from '../ds';
import { readHaSettings, readTriggers } from '../model/haSettings';
import { useOutboxState, useReplica, useSnapshot } from '../model/ReplicaProvider';
import { useApi } from './context';
import { copy } from './copy';
import { HaStatusFeed, HaStatusProvider } from './haStatus';
import { MediaBar, mediaBarShown } from './MediaBar';
import { DashboardPage } from './pages/DashboardPage';
import { EquipmentPage } from './pages/equipment/EquipmentPage';
import { ExercisesPage } from './pages/exercises/ExercisesPage';
import { DeviceSummary, MorePage } from './pages/MorePage';
import { NotFoundPage } from './pages/NotFoundPage';
import { SettingsPage } from './pages/settings/SettingsPage';
import { RoutineEditorPage } from './pages/routines/RoutineEditorPage';
import { RoutinesPage } from './pages/routines/RoutinesPage';
import { SessionDetailPage } from './pages/sessionDetail/SessionDetailPage';
import { SessionPage } from './pages/session/SessionPage';
import { StatsPage } from './pages/stats/StatsPage';
import { hrefOf, leave, openInApp, redirect, useRoute, type Route } from './router';
import { LoadFailed, ServerBanner } from './ServerBanner';
import { useDeviceStatus, type DeviceStatus } from './useDeviceStatus';
import { WebDimmer } from './WebDimmer';
import { useRunningSession } from './useRunningSession';

type Section = 'dashboard' | 'stats' | 'routines' | 'exercises' | 'equipment' | 'settings' | 'more';

/** The session page is under HOME (‹ HOME); a session detail is opened from Stats. */
function sectionOf(route: Route): Section | null {
  if (route.name === 'routine') return 'routines';
  if (route.name === 'exercise') return 'exercises';
  if (route.name === 'session') return 'dashboard';
  if (route.name === 'session_detail') return 'stats';
  return route.name === 'not_found' ? null : route.name;
}

const item = (section: Section, label: string, current: boolean): SbNavItem => ({
  key: section,
  label,
  icon: section,
  href: hrefOf(section === 'stats' ? { name: 'stats', range: '12w' } : { name: section }),
  current,
});

const menu: Section[] = ['dashboard', 'stats', 'routines', 'exercises', 'equipment', 'settings'];
const tabs: Section[] = ['dashboard', 'stats', 'routines', 'exercises', 'more'];
/** The phone reaches these through MORE. */
const underMore: (Section | null)[] = ['equipment', 'settings', 'more'];

function useVersion(): string {
  const api = useApi();
  const [version, setVersion] = useState('');
  useEffect(() => {
    let live = true;
    void api
      .health()
      .then((health) => {
        if (live) setVersion(health.version);
      })
      .catch(() => {});
    return () => {
      live = false;
    };
  }, [api]);
  return version;
}

/** The session pill (GLOSSARY) while a session runs: the routine, a deleted one's name too, and its variant. */
function useSessionPill(route: Route): SbPill | undefined {
  const running = useRunningSession();
  if (!running) return undefined;
  const { record, variant, open, routineId } = running;
  const name = record?.name ?? copy.dashboard.inProgress;
  return {
    label: copy.pill(name, variant),
    // The variant names its routine too (B1); without one, the routine's short name or first letter.
    shortLabel: variant || (record ? record.short || Array.from(record.name)[0]?.toUpperCase() : undefined),
    href: open ? hrefOf({ name: 'session', routineId: null, variant: null }) : undefined,
    ariaLabel: copy.sessionPill(name, variant),
    // Another routine's page, not started, is not the running session's.
    current: route.name === 'session' && (route.routineId === null || route.routineId === routineId),
  };
}

/** Whether the records have come, and if not whether the last try failed. */
function useLoad() {
  const replica = useReplica();
  const subscribe = useCallback((listener: () => void) => replica.subscribeExchanges(listener), [replica]);
  const loaded = useSyncExternalStore(subscribe, () => replica.loaded());
  const failed = useSyncExternalStore(subscribe, () => replica.loadError());
  return { loaded, failed };
}

/** Whether the web media bar shows here and now (`mediaBarShown`); `desktop` is measured on the shell. */
function useMediaBar(pill: SbPill | undefined, route: Route) {
  const width = useSbWidth();
  const { ref: shellRef, fits } = useSbFits(DESKTOP_PX);
  const snapshot = useSnapshot();
  const hasPlayer = readHaSettings(snapshot).mediaPlayer !== null;
  const shown = mediaBarShown({
    width,
    desktop: fits === true,
    // The pill is there exactly while a session runs; the session page shows a routine, started or not.
    running: pill !== undefined,
    onSessionPage: route.name === 'session',
    hasPlayer,
    stored: hasPlayer || readTriggers(snapshot).length > 0,
  });
  return [shown, shellRef] as const;
}

/**
 * The side menu's width (RESPONSIVE.md): below it the menu rail. `useSbFits` turns true again only from 1296 px
 * (its margin against a scrollbar flipping it), while the shell's CSS container query switches at 1280 itself: a window
 * widened from the rail to between 1280 and 1295 px has the side menu but keeps the rail's rule for the bar (only in a
 * workout). Accepted: no state is lost, and it settles with the next 16 px.
 */
const DESKTOP_PX = 1280;

export function AppFrame(props: { username: string; onLogOut: () => void }) {
  // Settings and the media bar share one Home Assistant status, live from the changes channel.
  return (
    <HaStatusProvider>
      <HaStatusFeed />
      <Frame {...props} />
      <WebDimmer />
    </HaStatusProvider>
  );
}

function Frame({ username, onLogOut }: { username: string; onLogOut: () => void }) {
  const route = useRoute();
  // The window's width, which is the shell's: asked outside the shell, right from the first render.
  const wide = useSbWidth() === 'wide';
  const device = useDeviceStatus();
  const version = useVersion();
  const { loaded, failed } = useLoad();
  const pill = useSessionPill(route);
  const [barShown, shellRef] = useMediaBar(pill, route);
  // MORE and a wrong address show nothing of the records.
  const needsRecords = route.name !== 'more' && route.name !== 'not_found';
  const viewport = useRef<HTMLDivElement>(null);
  const section = sectionOf(route);
  const [path] = hrefOf(route).split('?');
  const { waiting, durable } = useOutboxState();
  // The count LOG OUT was asked with, while the question is up.
  const [asked, setAsked] = useState<number | null>(null);
  const logOut = () => (waiting > 0 ? setAsked(waiting) : leave(onLogOut));

  // A new page starts at its top; another view of the same one (a stats range) stays.
  useLayoutEffect(() => {
    if (viewport.current) viewport.current.scrollTop = 0;
  }, [path]);

  // Before the paint, so MORE never shows on a wide page.
  useLayoutEffect(() => {
    if (wide && route.name === 'more') redirect('/');
  }, [wide, route.name]);

  return (
    <SbAppShell
      brand={copy.brand}
      pill={pill}
      navLabel={copy.nav.main}
      // Wide, the session page marks no menu item: the session pill is its way back.
      nav={menu.map((id) => item(id, copy.nav[id], id === section && route.name !== 'session'))}
      phoneNav={tabs.map((id) =>
        item(
          id,
          id === 'dashboard' ? copy.nav.home : copy.nav[id],
          id === 'more' ? underMore.includes(section) : id === section,
        ),
      )}
      foot={<Foot device={device} username={username} version={version} onLogOut={logOut} />}
      mediaBar={barShown ? <MediaBar /> : undefined}
      onNavigate={openInApp}
      viewportRef={viewport}
      ref={shellRef}
    >
      {needsRecords && !loaded ? (
        <SbPage title={copy.nav[sectionOf(route) as Section]} {...wayBack(route)}>
          {failed && <LoadFailed />}
        </SbPage>
      ) : (
        // A column at least as high as the scroller: a full-height page (the session page below 900 px) takes what the
        // banner leaves, and a taller page scrolls with the banner stuck under it.
        <div className="flex min-h-full flex-col">
          <Page route={route} username={username} device={device} version={version} onLogOut={logOut} />
          {/* Below the wide width the session page has it over its list (`ServerBanner`). */}
          {(wide || route.name !== 'session') && <ServerBanner />}
        </div>
      )}
      <SbConfirm
        open={asked !== null}
        title={copy.frame.logOutWaiting(asked ?? 0)}
        description={durable ? copy.frame.logOutKept : copy.frame.logOutKeptInTab}
        confirmLabel={copy.frame.logOut}
        onConfirm={() => {
          setAsked(null);
          leave(onLogOut);
        }}
        onCancel={() => setAsked(null)}
      />
    </SbAppShell>
  );
}

interface FootProps {
  device: DeviceStatus;
  username: string;
  version: string;
  onLogOut: () => void;
}

function Foot({ device, username, version, onLogOut }: FootProps) {
  return (
    <>
      <DeviceSummary {...device} />
      <SbBox direction="column" gap="2xs">
        <SbDivider />
        <SbBox direction="row" gap="xs" align="center" justify="between">
          <SbText variant="body" truncate>
            {username}
          </SbText>
          <SbButton variant="ghost" label={copy.frame.logOut} onClick={onLogOut} />
        </SbBox>
      </SbBox>
      {version && (
        <SbText variant="label" tone="description" className="tabular-nums">
          {copy.frame.version(version)}
        </SbText>
      )}
    </>
  );
}

interface PageProps {
  route: Route;
  username: string;
  device: DeviceStatus;
  version: string;
  onLogOut: () => void;
}

/** The phone's way back to MORE, on the pages reached through it. */
function wayBack(route: Route) {
  if (route.name !== 'equipment' && route.name !== 'settings') return {};
  return { back: { label: copy.nav.more, href: hrefOf({ name: 'more' }) }, titlePlacement: 'bar' as const };
}

/** The page of the address. */
function Page({ route, username, device, version, onLogOut }: PageProps) {
  switch (route.name) {
    case 'dashboard':
      return <DashboardPage />;
    case 'stats':
      return <StatsPage range={route.range} />;
    // One element for both, so the list and its search stay while rows are opened.
    case 'exercises':
    case 'exercise':
      return <ExercisesPage id={route.name === 'exercise' ? route.id : undefined} />;
    case 'routines':
      return <RoutinesPage />;
    case 'routine':
      return <RoutineEditorPage id={route.id} />;
    case 'more':
      return <MorePage device={device} version={version} onLogOut={onLogOut} />;
    case 'not_found':
      return <NotFoundPage />;
    case 'equipment':
      return <EquipmentPage />;
    case 'settings':
      return <SettingsPage username={username} />;
    case 'session':
      return <SessionPage route={route} />;
    case 'session_detail':
      return <SessionDetailPage key={route.id} id={route.id} />;
    default: {
      // Every route has its page; this only catches a route added without one.
      const missing: never = route;
      return missing;
    }
  }
}
