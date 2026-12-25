import type { HTMLAttributes, ReactNode, Ref } from 'react';
import { cx } from '../../foundation/cx';
import { SbNavigateContext, useSbNavigate, type SbNavigate } from '../../foundation/navigation';
import '../../foundation/stateLayer.css';
import { SbWidthProvider, useSbWidth } from '../../foundation/width';
import { SbIcon, type SbIconName } from '../SbIcon';
import { SbScroll } from '../SbScroll';
import { SbText } from '../SbText';
import './SbAppShell.css';

export interface SbNavItem {
  key: string;
  label: string;
  icon: SbIconName;
  href: string;
  /** The page shown belongs to this item. */
  current?: boolean;
}

export interface SbAppShellProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children'> {
  /** The product's name, at the top of the side menu. */
  brand: string;
  /** The side menu's items (wide). */
  nav: SbNavItem[];
  /** The bottom tab bar's items (medium and phone). */
  phoneNav: SbNavItem[];
  /** A free slot at the bottom of the side menu; medium and phone leave it out. @default undefined */
  foot?: ReactNode;
  /** The navigation's read-out name. */
  navLabel: string;
  /** A plain click on a menu item, tab, back link or breadcrumb. Call `preventDefault` to route in the app; without
   * it the link loads its page. @default undefined */
  onNavigate?: SbNavigate;
  /** The element that scrolls the page, for scroll-to work. @default undefined */
  viewportRef?: Ref<HTMLDivElement>;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
  /** The page: an `SbPage`. */
  children: ReactNode;
}

/** The app's frame, and its width: the `sb-shell` container and `SbWidthProvider`. */
export function SbAppShell({ onNavigate, ...rest }: SbAppShellProps) {
  return (
    <SbWidthProvider className="@container/sb-shell">
      <SbNavigateContext value={onNavigate}>
        <Frame {...rest} />
      </SbNavigateContext>
    </SbWidthProvider>
  );
}

type FrameProps = Omit<SbAppShellProps, 'onNavigate'>;

function Frame({ brand, nav, phoneNav, foot, navLabel, viewportRef, className, children, ...rest }: FrameProps) {
  const width = useSbWidth();
  const wide = width === 'wide';
  // `main` stays the second child in both forms, so the page is never mounted anew when the width changes.
  return (
    <div {...rest} data-component="SbAppShell" data-width={width} className={cx(className)}>
      {wide && (
        <div data-part="side">
          <SbScroll className="h-full">
            <div data-part="side-body">
              <div data-part="brand">
                <BrandMark />
                <SbText variant="label">{brand}</SbText>
              </div>
              <NavList part="nav" items={nav} label={navLabel} iconSize="sm" />
              {foot && <div data-part="foot">{foot}</div>}
            </div>
          </SbScroll>
        </div>
      )}
      <main data-part="content">
        <SbScroll className="h-full" viewportRef={viewportRef}>
          {children}
        </SbScroll>
      </main>
      {!wide && <NavList part="tabs" items={phoneNav} label={navLabel} iconSize="md" />}
    </div>
  );
}

interface NavListProps {
  part: 'nav' | 'tabs';
  items: SbNavItem[];
  label: string;
  iconSize: 'sm' | 'md';
}

function NavList({ part, items, label, iconSize }: NavListProps) {
  const navigate = useSbNavigate();
  return (
    <nav data-part={part} aria-label={label}>
      {items.map((item) => (
        <a
          key={item.key}
          href={item.href}
          aria-current={item.current ? 'page' : undefined}
          onClick={navigate(item.href)}
          data-part="item"
          className="sb-state-layer"
        >
          <SbIcon name={item.icon} size={iconSize} />
          <SbText variant="label" size={part === 'nav' ? 'sm' : 'xs'} tone="inherit">
            {item.label}
          </SbText>
        </a>
      ))}
    </nav>
  );
}

/** The mockups' mark beside the name: a cut-cornered square with a line. */
function BrandMark() {
  return (
    <svg width="18" height="18" viewBox="0 0 18 18" fill="none" stroke="currentColor" strokeWidth="1" aria-hidden>
      <path d="M0.5 0.5h12l5 5v12h-17zM5 9h8" />
    </svg>
  );
}
