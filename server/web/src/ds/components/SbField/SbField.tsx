import {
  useId,
  type HTMLAttributes,
  type InputHTMLAttributes,
  type ReactNode,
  type Ref,
  type SelectHTMLAttributes,
  type TextareaHTMLAttributes,
} from 'react';
import { cx } from '../../foundation/cx';
import { SbBox } from '../SbBox';
import { SbIcon } from '../SbIcon';
import { SbText } from '../SbText';
import { SbFieldContext, useSbFieldControl } from './fieldContext';
import './SbField.css';

export interface SbFieldProps extends HTMLAttributes<HTMLDivElement> {
  /** The control's name, above it. */
  label: string;
  /** The label is not shown and still names the control (table cells). @default false */
  labelHidden?: boolean;
  /** A line under the control. @default undefined */
  description?: string;
  /** What is wrong: shown under the control, which is marked invalid. @default undefined */
  error?: string;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
  /** One control: `SbField.Input`, `SbField.Select` or `SbField.TextArea`. */
  children: ReactNode;
}

function SbFieldRoot({ label, labelHidden = false, description, error, className, children, ...rest }: SbFieldProps) {
  const id = useId();
  const descriptionId = description ? `${id}-description` : undefined;
  const errorId = error ? `${id}-error` : undefined;
  const describedBy = cx(descriptionId, errorId) || undefined;
  return (
    <SbFieldContext.Provider value={{ id, describedBy, invalid: Boolean(error) }}>
      <SbBox
        {...rest}
        data-component="SbField"
        direction="column"
        gap="2xs"
        className={cx('min-w-0', className)}
      >
        <SbText as="label" htmlFor={id} variant="label" tone="description" className={labelHidden ? 'sr-only' : undefined}>
          {label}
        </SbText>
        {children}
        {description && (
          <SbText variant="body" tone="description" id={descriptionId}>
            {description}
          </SbText>
        )}
        {error && (
          <SbBox id={errorId} role="alert" direction="row" gap="xs" align="center" className="text-sb-warning">
            <SbIcon name="warning" size="sm" />
            <SbText variant="body" tone="inherit">
              {error}
            </SbText>
          </SbBox>
        )}
      </SbBox>
    </SbFieldContext.Provider>
  );
}

export interface SbFieldInputProps extends Omit<
  InputHTMLAttributes<HTMLInputElement>,
  'children' | 'id' | 'type' | 'value' | 'defaultValue' | 'onChange' | 'size'
> {
  /** The text. */
  value: string;
  /** The text was edited. */
  onValueChange: (value: string) => void;
  /** @default 'text' */
  type?: 'text' | 'password' | 'number';
  /** The `input` element. @default undefined */
  ref?: Ref<HTMLInputElement>;
}

function SbFieldInput({ value, onValueChange, type = 'text', ...rest }: SbFieldInputProps) {
  const field = useSbFieldControl(rest);
  return (
    <input
      {...rest}
      {...field}
      type={type}
      value={value}
      onChange={(event) => onValueChange(event.currentTarget.value)}
      data-part="control"
    />
  );
}

/** One choice of `SbField.Select`. */
export interface SbOptionItem {
  value: string;
  label: string;
  disabled?: boolean;
}

export interface SbFieldSelectProps extends Omit<
  SelectHTMLAttributes<HTMLSelectElement>,
  'children' | 'id' | 'value' | 'defaultValue' | 'onChange' | 'multiple' | 'size'
> {
  /** The chosen option's value. */
  value: string;
  /** Another option was chosen. */
  onValueChange: (value: string) => void;
  /** The choices, in order. */
  options: SbOptionItem[];
  /** The `select` element. @default undefined */
  ref?: Ref<HTMLSelectElement>;
}

function SbFieldSelect({ value, onValueChange, options, ...rest }: SbFieldSelectProps) {
  const field = useSbFieldControl(rest);
  return (
    <span data-part="select">
      <select
        {...rest}
        {...field}
        value={value}
        onChange={(event) => onValueChange(event.currentTarget.value)}
        data-part="control"
      >
        {options.map((option) => (
          <option key={option.value} value={option.value} disabled={option.disabled}>
            {option.label}
          </option>
        ))}
      </select>
      <SbIcon name="down" size="sm" />
    </span>
  );
}

export interface SbFieldTextAreaProps extends Omit<
  TextareaHTMLAttributes<HTMLTextAreaElement>,
  'children' | 'id' | 'value' | 'defaultValue' | 'onChange'
> {
  /** The text. */
  value: string;
  /** The text was edited. */
  onValueChange: (value: string) => void;
  /** Lines shown. @default 3 */
  rows?: number;
  /** Its height follows its text, from `rows` lines up (where the browser sizes fields to their content). @default false */
  grows?: boolean;
  /** The `textarea` element. @default undefined */
  ref?: Ref<HTMLTextAreaElement>;
}

function SbFieldTextArea({ value, onValueChange, rows = 3, grows = false, style, ...rest }: SbFieldTextAreaProps) {
  const field = useSbFieldControl(rest);
  return (
    <textarea
      {...rest}
      {...field}
      rows={rows}
      data-grows={grows || undefined}
      style={grows ? { ...style, ['--sb-field-rows' as string]: rows } : style}
      value={value}
      onChange={(event) => onValueChange(event.currentTarget.value)}
      data-part="control"
    />
  );
}

/** A label, one control, and its description and error. */
export const SbField = Object.assign(SbFieldRoot, {
  Input: SbFieldInput,
  Select: SbFieldSelect,
  TextArea: SbFieldTextArea,
});
