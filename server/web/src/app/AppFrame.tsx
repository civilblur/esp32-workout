/** The signed-in app: the shell with its navigation, and the page of the address. */
import { useEffect, useLayoutEffect, useRef, useState } from 'react';

import { SbAppShell, SbBox, SbButton, SbDivider, SbPage, SbText, useSbWidth, type SbNavItem } from '../ds';
import { useApi } from './context';
import { copy } from './copy';
import { DashboardPage } from './pages/DashboardPage';
import { DeviceSummary, MorePage } from './pages/MorePage';
import { NotFoundPage } from './pages/NotFoundPage';
import { hrefOf, leave, openInApp, redirect, useRoute, type Route } from './router';
import { ServerBanner } from './ServerBanner';
import { useDeviceStatus, type DeviceStatus } from './useDeviceStatus';

type Section = 'dashboard' | 'stats' | 'routines' | 'exercises' | 'equipment' | 'settings' | 'more';

function sectionOf(route: Route): Section | null {
  if (route.name === 'routine') return 'routines';
  if (route.name === 'exercise') return 'exercises';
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

export function AppFrame({ username, onLogOut }: { username: string; onLogOut: () => void }) {
  const route = useRoute();
  // The window's width, which is the shell's: asked outside the shell, right from the first render.
  const wide = useSbWidth() === 'wide';
  const device = useDeviceStatus();
  const version = useVersion();
  const viewport = useRef<HTMLDivElement>(null);
  const section = sectionOf(route);
  const [path] = hrefOf(route).split('?');
  const logOut = () => leave(onLogOut);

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
      navLabel={copy.nav.main}
      nav={menu.map((id) => item(id, copy.nav[id], id === section))}
      phoneNav={tabs.map((id) =>
        item(
          id,
          id === 'dashboard' ? copy.nav.home : copy.nav[id],
          id === 'more' ? underMore.includes(section) : id === section,
        ),
      )}
      foot={<Foot device={device} username={username} version={version} onLogOut={logOut} />}
      onNavigate={openInApp}
      viewportRef={viewport}
    >
      <Page route={route} device={device} version={version} onLogOut={logOut} />
      <ServerBanner />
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
  device: DeviceStatus;
  version: string;
  onLogOut: () => void;
}

/** The pages still to come show their title only. */
function Page({ route, device, version, onLogOut }: PageProps) {
  const toMore = { label: copy.nav.more, href: hrefOf({ name: 'more' }) };
  switch (route.name) {
    case 'dashboard':
      return <DashboardPage />;
    case 'more':
      return <MorePage device={device} version={version} onLogOut={onLogOut} />;
    case 'not_found':
      return <NotFoundPage />;
    case 'equipment':
    case 'settings':
      return (
        <SbPage key={route.name} title={copy.nav[route.name]} back={toMore} titlePlacement="bar">
          {null}
        </SbPage>
      );
    default: {
      const title = copy.nav[sectionOf(route) as Section];
      return (
        <SbPage key={route.name} title={title}>
          {null}
        </SbPage>
      );
    }
  }
}
