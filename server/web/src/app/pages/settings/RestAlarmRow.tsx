/** The rest alarm: which sound, and a button that plays it. */
import { SbBox, SbField, SbIconButton } from '../../../ds';
import type { RestAlarm } from '../../../model/records';
import { copy } from '../../copy';
import { getAudioContext, playRestAlarm, REST_ALARMS } from './sounds';

const words = copy.settings;
const options = REST_ALARMS.map((alarm) => ({ value: alarm, label: words.alarms[alarm] }));

export function RestAlarmRow({ value, onChange }: { value: RestAlarm; onChange: (value: RestAlarm) => void }) {
  const play = () => {
    const context = getAudioContext();
    if (context) playRestAlarm(value, context);
  };
  return (
    <SbBox direction="row" gap="xs" align="end">
      <SbField label={words.restAlarm} className="grow">
        <SbField.Select
          value={value}
          options={options}
          onValueChange={(next) => onChange(REST_ALARMS.find((alarm) => alarm === next)!)}
        />
      </SbField>
      <SbIconButton icon="play" variant="secondary" label={words.playAlarm} onClick={play} />
    </SbBox>
  );
}
