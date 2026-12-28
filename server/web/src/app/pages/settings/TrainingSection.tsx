/** TRAINING: the weekly target, the reminder and the heads-up, as far as the device steps them (W28). */
import { useId } from 'react';

import { SbBox, SbCard, SbStepper, SbText, type SbStepperProps } from '../../../ds';
import type { TrainingSettings } from '../../../model/records';
import { copy } from '../../copy';
import { AlarmStopRow, RestAlarmRow } from './RestAlarmRow';

const words = copy.settings;

/** The heads-up is at least a day short of the reminder, as the device's `get_heads_up_limits`. */
export const headsUpMax = (remindAfterDays: number) => Math.max(remindAfterDays - 1, 0);

interface SectionProps {
  draft: TrainingSettings;
  onChange: (draft: TrainingSettings) => void;
  className?: string;
}

export function TrainingSection({ draft, onChange, className }: SectionProps) {
  const setReminder = (remindAfterDays: number) => {
    // A sooner reminder takes the heads-up down with it (`step_setting`).
    const headsUpDays =
      remindAfterDays < draft.remindAfterDays
        ? Math.min(draft.headsUpDays, headsUpMax(remindAfterDays))
        : draft.headsUpDays;
    onChange({ ...draft, remindAfterDays, headsUpDays });
  };
  const off = draft.headsUpDays === 0;

  return (
    <SbCard title={words.training} className={className}>
      <SbBox className="grid grid-cols-[repeat(auto-fit,minmax(11rem,1fr))] gap-sb-lg">
        <Setting
          label={words.weeklyTarget}
          value={draft.weeklyTarget}
          min={1}
          max={7}
          unit={words.days(draft.weeklyTarget)}
          lessLabel={words.lowerTarget}
          moreLabel={words.raiseTarget}
          onValueChange={(weeklyTarget) => onChange({ ...draft, weeklyTarget })}
        />
        <Setting
          label={words.reminderAfter}
          value={draft.remindAfterDays}
          min={2}
          max={14}
          unit={words.days(draft.remindAfterDays)}
          lessLabel={words.remindSooner}
          moreLabel={words.remindLater}
          onValueChange={setReminder}
        />
        <Setting
          label={words.headsUp}
          value={draft.headsUpDays}
          min={0}
          max={headsUpMax(draft.remindAfterDays)}
          format={off ? () => words.off : String}
          unit={off ? undefined : words.dayBefore(draft.headsUpDays)}
          lessLabel={words.headsUpCloser}
          moreLabel={words.headsUpEarlier}
          onValueChange={(headsUpDays) => onChange({ ...draft, headsUpDays })}
        />
        <RestAlarmRow value={draft.restAlarm} onChange={(restAlarm) => onChange({ ...draft, restAlarm })} />
        <AlarmStopRow
          value={draft.restAlarmStopS}
          onChange={(restAlarmStopS) => onChange({ ...draft, restAlarmStopS })}
        />
      </SbBox>
    </SbCard>
  );
}

/** A stepper under its name. */
function Setting({ label, ...stepper }: Omit<SbStepperProps, 'label'> & { label: string }) {
  const id = useId();
  return (
    <SbBox direction="column" gap="2xs">
      <SbText id={id} variant="label" tone="description">
        {label}
      </SbText>
      <SbStepper label={label} aria-labelledby={id} {...stepper} />
    </SbBox>
  );
}
