/** The phone's MORE page: what the side menu has beyond the tabs. */
import { SbBox, SbListRow, SbPage, SbText, useSbWidth } from '../../ds';
import { copy } from '../copy';
import { hrefOf, openInApp, type Route } from '../router';
import type { DeviceStatus } from '../useDeviceStatus';

export function DeviceSummary({ name, text }: DeviceStatus) {
  return (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {copy.frame.device}
      </SbText>
      {name && <SbText variant="body">{name}</SbText>}
      <SbText variant="body" tone="description" className="tabular-nums">
        {text}
      </SbText>
    </SbBox>
  );
}

const pages: { route: Route; label: string }[] = [
  { route: { name: 'equipment' }, label: copy.nav.equipment },
  { route: { name: 'settings' }, label: copy.nav.settings },
];

export interface MorePageProps {
  device: DeviceStatus;
  /** Empty until the server has said. */
  version: string;
  onLogOut: () => void;
}

export function MorePage({ device, version, onLogOut }: MorePageProps) {
  // The text beside the rows starts where theirs does.
  const inset = useSbWidth() === 'phone' ? 'md' : 'lg';
  return (
    <SbPage title={copy.nav.more} bodyPx="none">
      <SbBox px={inset}>
        <DeviceSummary {...device} />
      </SbBox>
      <SbBox direction="column">
        {pages.map(({ route, label }) => (
          <SbListRow
            key={route.name}
            label={label}
            href={hrefOf(route)}
            onClick={(event) => openInApp(hrefOf(route), event)}
            chevron
          />
        ))}
        <SbListRow label={copy.frame.logOut} onClick={onLogOut} />
      </SbBox>
      {version && (
        <SbBox px={inset}>
          <SbText variant="label" tone="description" className="tabular-nums">
            {copy.frame.version(version)}
          </SbText>
        </SbBox>
      )}
    </SbPage>
  );
}
