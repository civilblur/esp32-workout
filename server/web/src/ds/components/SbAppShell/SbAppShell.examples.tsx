import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbText } from '../SbText';
import { SbAppShell, type SbNavItem } from './SbAppShell';

export const layer: SbComponentLayer = 'layouts';

const items: SbNavItem[] = [
  { key: 'home', label: 'Home', icon: 'dashboard', href: '#home', current: true },
  { key: 'stats', label: 'Stats', icon: 'stats', href: '#stats' },
  { key: 'more', label: 'More', icon: 'more', href: '#more' },
];

export const examples: SbExample[] = [
  {
    // It takes the width of its place: narrow the window for the tab bar.
    name: 'side menu or tab bar by width',
    render: () => (
      <SbAppShell
        brand="Brand"
        navLabel="Main"
        nav={items}
        phoneNav={items}
        foot={<SbText variant="body">Foot</SbText>}
        onNavigate={(_href, event) => event.preventDefault()}
        className="h-96!"
      >
        <SbText variant="body">Content</SbText>
      </SbAppShell>
    ),
  },
];
