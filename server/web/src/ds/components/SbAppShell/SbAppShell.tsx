import { useContext, useEffect, useLayoutEffect, useRef, useState, type CSSProperties, type HTMLAttributes, type MouseEvent, type ReactNode, type Ref } from 'react';
import { cx } from '../../foundation/cx';
import { prefersMotion } from '../../foundation/motion';
import { SbNavigateContext, useSbNavigate, type SbNavigate } from '../../foundation/navigation';
import { SbPillContext, type SbPill } from '../../foundation/pill';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { useSbMessages } from '../../foundation/SbProvider';
import { SbWidthProvider, useSbWidth } from '../../foundation/width';
import { SbDivider } from '../SbDivider';
import { SbIcon, type SbIconName } from '../SbIcon';
import { SbIconButton } from '../SbIconButton';
import { SbLayer } from '../SbLayer';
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
  /** The session pill: wide the side menu's first item over a divider, medium and phone the end of the top bar of
   * every `SbPage` without `hidePill`. @default undefined */
  pill?: SbPill;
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

/** The scan line runs once per load of the app, not per shell. */
let scanned = false;

/** With motion on, one thin line runs down the content when the app first shows, then is gone for good. */
function useScan() {
  const [scan, setScan] = useState(() => !scanned && prefersMotion());
  useEffect(() => {
    scanned = true;
  }, []);
  return { scan, end: () => setScan(false) };
}

function Frame({ brand, nav, phoneNav, pill, foot, navLabel, viewportRef, className, children, ...rest }: FrameProps) {
  const width = useSbWidth();
  const wide = width === 'wide';
  const { scan, end } = useScan();
  const messages = useSbMessages();
  // The menu rail's MENU (900 to 1279 px: SbAppShell.css): the side menu itself as a layer from the left.
  const [menuOpen, setMenuOpen] = useState(false);
  // Below 900 px there is no rail: the menu closes, so it does not come back by itself when the rail does.
  if (!wide && menuOpen) setMenuOpen(false);
  // In the menu layer, under its MENU title, no brand row: one title.
  const side = (onPick?: () => void) => (
    <>
      {!onPick && (
        <div data-part="brand">
          <BrandMark />
          <SbText variant="label">{brand}</SbText>
        </div>
      )}
      <NavList part="nav" items={nav} pill={pill} label={navLabel} iconSize="sm" onPick={onPick} />
      {foot && <div data-part="foot">{foot}</div>}
    </>
  );
  // `main` stays the second child in both forms, so the page is never mounted anew when the width changes.
  return (
    <div {...rest} data-component="SbAppShell" data-width={width} className={cx(className)}>
      {wide && (
        <div data-part="side">
          <SbScroll className="h-full">
            <div data-part="side-body">
              <SbIconButton
                data-part="menu-button"
                icon="menu"
                iconSize="md"
                label={messages.shell.openMenu}
                aria-expanded={menuOpen}
                aria-haspopup="dialog"
                onClick={() => setMenuOpen(true)}
              />
              {side()}
            </div>
          </SbScroll>
        </div>
      )}
      <main data-part="content">
        <SbScroll className="h-full" viewportRef={viewportRef}>
          <SbPillContext value={wide ? undefined : pill}>{children}</SbPillContext>
        </SbScroll>
        {scan && <span data-part="scan" aria-hidden onAnimationEnd={end} />}
      </main>
      {!wide && <NavList part="tabs" items={phoneNav} label={navLabel} iconSize="md" />}
      <SbLayer
        open={wide && menuOpen}
        side="start"
        title={messages.shell.menu}
        data-part="menu"
        onClose={() => setMenuOpen(false)}
      >
        <div data-part="side-body">{side(() => setMenuOpen(false))}</div>
      </SbLayer>
    </div>
  );
}

interface NavListProps {
  part: 'nav' | 'tabs';
  items: SbNavItem[];
  label: string;
  iconSize: 'sm' | 'md';
  /** First in the list, over a divider. @default undefined */
  pill?: SbPill;
  /** An item was picked (the menu layer closes). @default undefined */
  onPick?: () => void;
}

/** Where the current item is in the list: its start and size along the list's axis, and across it. */
interface MarkerBox {
  at: number;
  size: number;
  crossAt: number;
  crossSize: number;
  /** Placed by a resize: it jumps with the items rather than sliding behind them. */
  instant: boolean;
}

const sameBox = (a: MarkerBox | null, b: Omit<MarkerBox, 'instant'>) =>
  a !== null && a.at === b.at && a.size === b.size && a.crossAt === b.crossAt && a.crossSize === b.crossSize;

/**
 * The current item's mark as one marker that slides between items (with motion on): down the side menu (the item's
 * whole box: its fill and its line), along the tab bar (its line). It slides when the current item changes; when the
 * list resizes (a window resize, a rotation) it jumps with the items; its first placement does not slide.
 */
function useMarker(part: NavListProps['part'], current: string | undefined) {
  const ref = useRef<HTMLElement>(null);
  const [box, setBox] = useState<MarkerBox | null>(null);
  useLayoutEffect(() => {
    const nav = ref.current;
    const item = nav?.querySelector<HTMLElement>('[aria-current="page"]');
    if (!nav || !item) {
      setBox(null);
      return;
    }
    const place = (instant: boolean) => {
      const next =
        part === 'nav'
          ? { at: item.offsetTop, size: item.offsetHeight, crossAt: item.offsetLeft, crossSize: item.offsetWidth }
          : { at: item.offsetLeft, size: item.offsetWidth, crossAt: 0, crossSize: 0 };
      // Unchanged (the observer's first call), it stays as it is, so a slide under way runs on.
      setBox((previous) => (sameBox(previous, next) ? previous : { ...next, instant }));
    };
    place(false);
    const observer = new ResizeObserver(() => place(true));
    observer.observe(nav);
    return () => observer.disconnect();
  }, [part, current]);
  return { ref, box };
}

function NavList({ part, items, pill, label, iconSize, onPick }: NavListProps) {
  const navigate = useSbNavigate();
  const go = useContext(SbNavigateContext);
  const { ref, box } = useMarker(part, pill?.current ? 'pill' : items.find((item) => item.current)?.key);
  const click = (href: string) => (event: MouseEvent<HTMLAnchorElement>) => {
    if (!onPick) return navigate(href)(event);
    // A modified or middle click is the browser's (a new tab): the menu stays.
    if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    // The menu closes first (the focus back on MENU), then the shell goes: a leave guard's confirm that the
    // move opens takes MENU as its opener, not this link, which is gone.
    event.preventDefault();
    onPick();
    const plain = { button: 0, preventDefault() {} } as unknown as Parameters<SbNavigate>[1];
    setTimeout(() => go?.(href, plain), 0);
  };
  const pillBody = pill && (
    <>
      <span data-part="pill-dot" aria-hidden>
        <span className="sb-pill-dot" />
      </span>
      <SbText variant="label" size="sm" tone="inherit" data-part="label">
        {pill.label}
      </SbText>
    </>
  );
  return (
    <nav ref={ref} data-part={part} aria-label={label}>
      {/* First, so the items are drawn over it. */}
      {box && (
        <span
          data-part="marker"
          data-instant={box.instant || undefined}
          aria-hidden
          style={
            {
              '--sb-app-shell-marker-offset': `${box.at}px`,
              '--sb-app-shell-marker-size': `${box.size}px`,
              '--sb-app-shell-marker-cross-offset': `${box.crossAt}px`,
              '--sb-app-shell-marker-cross-size': `${box.crossSize}px`,
            } as CSSProperties
          }
        />
      )}
      {pill && (
        <>
          {pill.href === undefined ? (
            <span data-part="item" data-pill>
              {pillBody}
            </span>
          ) : (
            <a
              href={pill.href}
              aria-label={pill.ariaLabel}
              aria-current={pill.current ? 'page' : undefined}
              onClick={click(pill.href)}
              data-part="item"
              data-pill
              className="sb-state-layer sb-state-line"
            >
              {pillBody}
            </a>
          )}
          <SbDivider data-part="pill-rule" aria-hidden />
        </>
      )}
      {items.map((item) => (
        <a
          key={item.key}
          href={item.href}
          aria-current={item.current ? 'page' : undefined}
          onClick={click(item.href)}
          data-part="item"
          className={part === 'nav' ? 'sb-state-layer sb-state-line' : 'sb-state-layer'}
        >
          <SbIcon name={item.icon} size={iconSize} />
          <SbText variant="label" size={part === 'nav' ? 'sm' : 'xs'} tone="inherit" data-part="label">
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
