// The barrel: the only entry the app imports. Components join it as they are built.
export type { SbDimensionProps, SbLayoutProps, SbMarginProps, SbPaddingProps } from './foundation/props';
export { SbProvider, useSbMessages, useSbTheme } from './foundation/SbProvider';
export type { SbMessagesOverride, SbProviderProps } from './foundation/SbProvider';
export { SbWidthProvider, useSbFits, useSbWidth } from './foundation/width';
export type { SbWidthProviderProps } from './foundation/width';
export type {
  SbAlign,
  SbComponentLayer,
  SbDirection,
  SbExample,
  SbJustify,
  SbSpacing,
  SbTextSize,
  SbTheme,
  SbTone,
  SbWidth,
} from './foundation/types';
export type { SbMessages } from './locales/en';
export type { SbGroupKey } from './tokens/source';
// Motion for an app part that plays its own (the dumbbell drawing's plates, DESIGN-LANGUAGE "Motion").
export { prefersMotion } from './foundation/motion';
export { durationValues, easingValues } from './tokens/values';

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

// Elements.
export { SbBadge } from './components/SbBadge/SbBadge';
export type { SbBadgeProps, SbBadgeVariant } from './components/SbBadge/SbBadge';
export { SbButton } from './components/SbButton/SbButton';
export type { SbButtonProps, SbButtonSize, SbButtonVariant } from './components/SbButton/SbButton';
export { SbChip } from './components/SbChip/SbChip';
export type { SbChipProps } from './components/SbChip/SbChip';
export { SbIconButton } from './components/SbIconButton/SbIconButton';
export type { SbIconButtonProps, SbIconButtonTone, SbIconButtonVariant } from './components/SbIconButton/SbIconButton';
export { SbRadio } from './components/SbRadio/SbRadio';
export type { SbRadioProps } from './components/SbRadio/SbRadio';
export { SbCheckbox } from './components/SbCheckbox/SbCheckbox';
export type { SbCheckboxProps } from './components/SbCheckbox/SbCheckbox';

// Shells.
export { SbActionGroup } from './components/SbActionGroup/SbActionGroup';
export type { SbActionGroupProps } from './components/SbActionGroup/SbActionGroup';
export { SbCard } from './components/SbCard/SbCard';
export type { SbCardProps } from './components/SbCard/SbCard';
export { SbField } from './components/SbField/SbField';
export type {
  SbFieldInputProps,
  SbFieldProps,
  SbFieldTextAreaProps,
  SbOptionItem,
} from './components/SbField/SbField';
export { SbListRow } from './components/SbListRow/SbListRow';
export type { SbListRowProps } from './components/SbListRow/SbListRow';
export { SbReadout } from './components/SbReadout/SbReadout';
export type { SbReadoutProps } from './components/SbReadout/SbReadout';

// Composites.
export { SbBars } from './components/SbBars/SbBars';
export type { SbBarItem, SbBarsProps } from './components/SbBars/SbBars';
export { SbConfirm } from './components/SbConfirm/SbConfirm';
export type { SbConfirmProps } from './components/SbConfirm/SbConfirm';
export { heatMapWidth, SbHeatMap } from './components/SbHeatMap/SbHeatMap';
export type { SbHeatMapProps, SbHeatWeek } from './components/SbHeatMap/SbHeatMap';
export { SbLayer } from './components/SbLayer/SbLayer';
export type { SbLayerProps } from './components/SbLayer/SbLayer';
export { SbPointChart } from './components/SbPointChart/SbPointChart';
export type { SbChartPoint, SbPointChartProps } from './components/SbPointChart/SbPointChart';
export { SbSelect } from './components/SbSelect/SbSelect';
export type { SbSelectProps } from './components/SbSelect/SbSelect';
export { SbSegmented } from './components/SbSegmented/SbSegmented';
export type { SbSegmentedProps } from './components/SbSegmented/SbSegmented';
export { SbSplitButton } from './components/SbSplitButton/SbSplitButton';
export type { SbSplitButtonProps } from './components/SbSplitButton/SbSplitButton';
export { SbMediaBar } from './components/SbMediaBar/SbMediaBar';
export type { SbMediaBarProps, SbMediaBarStatus, SbMediaBarTrigger } from './components/SbMediaBar/SbMediaBar';
export { SbStepper } from './components/SbStepper/SbStepper';
export type { SbStepperProps } from './components/SbStepper/SbStepper';
export { SbTable } from './components/SbTable/SbTable';
export type { SbTableColumn, SbTableProps } from './components/SbTable/SbTable';

// Layouts.
export { SbAppShell } from './components/SbAppShell/SbAppShell';
export type { SbAppShellProps, SbNavItem } from './components/SbAppShell/SbAppShell';
export { SbPage } from './components/SbPage/SbPage';
export type { SbPageLink, SbPageProps, SbPageTitlePlacement } from './components/SbPage/SbPage';
export type { SbNavigate } from './foundation/navigation';
export type { SbPill } from './foundation/pill';
