import { useCallback, useContext, useEffect, useRef, useState, type HTMLAttributes, type ReactNode, type Ref } from 'react';
import { cx } from '../../foundation/cx';
import { useSbEntering } from '../../foundation/motion';
import { useSbNavigate } from '../../foundation/navigation';
import { SbPillContext, type SbPill } from '../../foundation/pill';
import { resolvePadding } from '../../foundation/props';
import type { SbSpacing, SbTone } from '../../foundation/types';
import '../../foundation/motion.css';
import '../../foundation/stateLayer.css';
import { useSbWidth } from '../../foundation/width';
import { delayValues, durationValues } from '../../tokens/values';
import { SbHeading } from '../SbHeading';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import './SbPage.css';

export interface SbPageLink {
  label: string;
  href: string;
  /** The read-out name, where the label does not say enough. @default undefined */
  ariaLabel?: string;
  /** A back link only: the chevron alone in a 44 px square, read out by `ariaLabel` (else `label`). @default false */
  labelHidden?: boolean;
}

export type SbPageTitlePlacement = 'hidden' | 'bar' | 'body';

export interface SbPageProps extends Omit<HTMLAttributes<HTMLDivElement>, 'title'> {
  /** The page's name: its level 1 heading. */
  title: string;
  /** A label over the title, saying what is so about what the page shows (IN PROGRESS). With it the title takes a list
   * row's size, and in the top bar both stand after `back`, where `titlePlacement` has no say. @default undefined */
  titleLabel?: string;
  /** The colour role of `titleLabel`. @default 'description' */
  titleLabelTone?: SbTone;
  /** `full`: the room its parent flex column leaves (the app's frame: the shell's scroller less the server banner),
   * with the column a flex column, so a section that grows takes the room left (a list that scrolls over a form fixed
   * under it). @default 'auto' */
  height?: 'auto' | 'full';
  /** Medium and phone: the link at the top bar's start, in the title's place. Wide leaves it out. @default undefined */
  back?: SbPageLink;
  /** Where the title goes when `back` has its place: read out only, centred in the bar, or a headline over the
   * content. @default 'hidden' */
  titlePlacement?: SbPageTitlePlacement;
  /** A free slot beside the large title: before it in the wide header, at its row's end with `titlePlacement`
   * `body`. The top bar has none. @default undefined */
  media?: ReactNode;
  /** A line under the large title (a date range), wherever `media` also shows. @default undefined */
  description?: string;
  /** Medium and phone: the body's side padding; `none` runs rows to the screen's edges. Wide ignores it.
   * @default undefined */
  bodyPx?: SbSpacing;
  /** Medium and phone: the body's padding above and below; `none` puts the content against the top bar. Wide ignores
   * it. @default undefined */
  bodyPy?: SbSpacing;
  /** Wide: the link above the title. Medium and phone leave it out. @default undefined */
  breadcrumb?: SbPageLink;
  /** What is so about the page ("Unsaved changes"), announced when it changes. @default undefined */
  status?: string;
  /** A free slot at the header's end; medium and phone have room for one action. @default undefined */
  actions?: ReactNode;
  /** Medium and phone: no session pill at the top bar's end (a page whose own header says what runs).
   * @default false */
  hidePill?: boolean;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
  /** The page's sections. */
  children: ReactNode;
}

/** How many sections are staggered; the rest come with the last of them. */
const STAGGERED = 8;
/** A page enters for as long as its last staggered section takes. */
const ENTER_MS = (STAGGERED - 1) * delayValues.stagger + durationValues.medium;

/** Both its forms are drawn; the bar's CSS shows one of them. */
const pillBody = ({ label, shortLabel }: SbPill) => {
  // Where a long label is cut, its part from the last dot (the variant) stays whole.
  const dot = label.lastIndexOf('·');
  const cut = dot > 0 ? dot - 1 : label.length;
  return (
    <>
      <span aria-hidden className="sb-pill-dot" />
      <span data-part="pill-words" className="min-w-0">
        <SbText variant="label" tone="inherit" truncate>
          {label.slice(0, cut)}
        </SbText>
        {cut < label.length && (
          <SbText variant="label" tone="inherit" className="flex-none whitespace-pre">
            {label.slice(cut)}
          </SbText>
        )}
      </span>
      {shortLabel && (
        <span data-part="pill-short">
          <SbText variant="label" tone="inherit">
            {shortLabel}
          </SbText>
        </span>
      )}
    </>
  );
};

/**
 * A page's header and padding: the header row when wide, else the 56 px top bar. When it appears (a navigation), its
 * sections come in one after another and its header's line draws in. A section that appears while they do plays its
 * whole entrance; one that appears after them comes at once.
 */
export function SbPage({
  title,
  titleLabel,
  titleLabelTone = 'description',
  height = 'auto',
  back,
  titlePlacement = 'hidden',
  breadcrumb,
  status,
  actions,
  media,
  description,
  bodyPx,
  bodyPy,
  hidePill = false,
  className,
  children,
  ref,
  ...rest
}: SbPageProps) {
  const width = useSbWidth();
  const navigate = useSbNavigate();
  const wide = width === 'wide';
  const shellPill = useContext(SbPillContext);
  const pill = wide || hidePill ? undefined : shellPill;
  const placement = !wide && back && titleLabel === undefined ? titlePlacement : undefined;
  const own = useRef<HTMLDivElement>(null);
  const entering = useSbEntering(ENTER_MS, own);
  const rootRef = useCallback(
    (element: HTMLDivElement | null) => {
      own.current = element;
      if (typeof ref === 'function') ref(element);
      else if (ref) ref.current = element;
    },
    [ref],
  );

  // The sticky wide header's height on the page's scroller (`--sb-page-header-size`), its scroll padding: a control
  // scrolled to on focus stops below the header, not under it (WCAG 2.4.11).
  const [header, setHeader] = useState<HTMLElement | null>(null);
  useEffect(() => {
    const scroller = header?.closest<HTMLElement>('[data-component="SbScroll"]');
    if (!header || !scroller) return;
    const publish = () =>
      scroller.style.setProperty('--sb-page-header-size', `${Math.ceil(header.getBoundingClientRect().height)}px`);
    publish();
    const observer = new ResizeObserver(publish);
    observer.observe(header);
    return () => {
      observer.disconnect();
      scroller.style.removeProperty('--sb-page-header-size');
    };
  }, [header]);

  // Always in the document, so a status that appears is announced.
  const statusText = (
    <SbText as="div" variant="body" tone="description" role="status" data-part="status" className={status ? '' : 'sr-only'}>
      {status}
    </SbText>
  );
  const end = (
    <div data-part="end">
      {placement !== 'bar' && statusText}
      {actions}
      {pill &&
        (pill.href === undefined ? (
          <span data-part="pill">{pillBody(pill)}</span>
        ) : (
          <a
            href={pill.href}
            onClick={navigate(pill.href)}
            aria-label={pill.ariaLabel}
            data-part="pill"
            className="sb-state-layer sb-state-line"
          >
            {pillBody(pill)}
          </a>
        ))}
    </div>
  );
  const barTitle = (hidden: boolean) => (
    <SbHeading level={1} variant="title" data-part="title" className={hidden ? 'sr-only' : 'truncate'}>
      {title}
    </SbHeading>
  );

  const descriptionText = description && (
    <SbText as="p" variant="body" tone="description" className="tabular-nums">
      {description}
    </SbText>
  );
  const mediaSlot = media && <div data-part="media">{media}</div>;
  const labelText = titleLabel !== undefined && (
    <SbText variant="label" tone={titleLabelTone} truncate>
      {titleLabel}
    </SbText>
  );

  // `children` keeps its place in every form, so the page is never mounted anew when the width changes.
  return (
    <div
      {...rest}
      ref={rootRef}
      data-component="SbPage"
      data-width={width}
      data-height={height}
      data-entering={entering || undefined}
      className={cx(className)}
    >
      {!wide && (
        <header
          data-part="bar"
          data-back={back ? true : undefined}
          data-title-placement={placement}
          data-pill={pill ? true : undefined}
          data-actions={actions ? true : undefined}
        >
          {back ? (
            <a
              href={back.href}
              onClick={navigate(back.href)}
              aria-label={back.ariaLabel ?? (back.labelHidden ? back.label : undefined)}
              data-part="back"
              data-label-hidden={back.labelHidden || undefined}
              className="sb-state-layer sb-state-line"
            >
              <SbIcon name="back" />
              {!back.labelHidden && (
                <SbText variant="label" size="sm" tone="inherit" className="line-clamp-2 min-w-0 wrap-anywhere">
                  {back.label}
                </SbText>
              )}
            </a>
          ) : (
            titleLabel === undefined && barTitle(false)
          )}
          {titleLabel !== undefined && (
            <div data-part="titles">
              {labelText}
              <SbHeading level={1} variant="title" className="truncate">
                {title}
              </SbHeading>
            </div>
          )}
          {placement === 'hidden' && barTitle(true)}
          {placement === 'bar' && barTitle(false)}
          {end}
        </header>
      )}
      <div data-part="body" className={(!wide && resolvePadding({ px: bodyPx, py: bodyPy })) || undefined}>
        <div data-part="column" className="max-w-sb-page">
          {wide && (
            <header data-part="header" ref={setHeader}>
              <div data-part="heading">
                {mediaSlot}
                <div data-part="titles">
                  {breadcrumb && (
                    <a href={breadcrumb.href} onClick={navigate(breadcrumb.href)} data-part="breadcrumb" className="sb-state-layer sb-state-line">
                      <SbText variant="label" tone="inherit">
                        {breadcrumb.label}
                        <span aria-hidden> /</span>
                      </SbText>
                    </a>
                  )}
                  {labelText}
                  <SbHeading level={1} variant={titleLabel === undefined ? undefined : 'title'}>
                    {title}
                  </SbHeading>
                  {descriptionText}
                </div>
              </div>
              {end}
            </header>
          )}
          {placement === 'bar' && statusText}
          {placement === 'body' && (
            <div data-part="headline">
              <div data-part="titles">
                <SbHeading level={1} variant="headline">
                  {title}
                </SbHeading>
                {descriptionText}
              </div>
              {mediaSlot}
            </div>
          )}
          {children}
        </div>
      </div>
    </div>
  );
}
