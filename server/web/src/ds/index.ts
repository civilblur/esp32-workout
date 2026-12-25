// The barrel: the only entry the app imports. Components join it as they are built.
export type { SbDimensionProps, SbLayoutProps, SbMarginProps, SbPaddingProps } from './foundation/props';
export { SbProvider, useSbMessages, useSbTheme } from './foundation/SbProvider';
export type { SbMessagesOverride, SbProviderProps } from './foundation/SbProvider';
export type {
  SbAlign,
  SbDirection,
  SbExample,
  SbJustify,
  SbLayer,
  SbSpacing,
  SbTextSize,
  SbTheme,
  SbTone,
  SbWidth,
} from './foundation/types';
export type { SbMessages } from './locales/en';

// Primitives. SbSurface is internal and stays out.
export { SbBox } from './components/SbBox/SbBox';
export type { SbBoxElement, SbBoxProps } from './components/SbBox/SbBox';
export { SbDivider } from './components/SbDivider/SbDivider';
export type { SbDividerOrientation, SbDividerProps } from './components/SbDivider/SbDivider';
export { SbHeading } from './components/SbHeading/SbHeading';
export type { SbHeadingLevel, SbHeadingProps, SbHeadingVariant } from './components/SbHeading/SbHeading';
export { SbIcon } from './components/SbIcon/SbIcon';
export type { SbIconName, SbIconProps, SbIconSize } from './components/SbIcon/SbIcon';
export { SbScroll } from './components/SbScroll/SbScroll';
export type { SbScrollAxis, SbScrollProps } from './components/SbScroll/SbScroll';
export type { SbTextType, SbTextVariant } from './components/SbText/resolveText';
export { SbText } from './components/SbText/SbText';
export type { SbTextElement, SbTextProps } from './components/SbText/SbText';
