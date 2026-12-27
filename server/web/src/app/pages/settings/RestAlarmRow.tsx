/** The rest alarm: which sound, and a button that plays it; and how long it rings. */
import { SbBox, SbField, SbIconButton, SbSelect } from '../../../ds';
import { REST_ALARM_STOPS, type RestAlarm, type RestAlarmStop } from '../../../model/records';
import { copy } from '../../copy';
import { getAudioContext, playRestAlarm, REST_ALARMS } from './sounds';

const words = copy.settings;
const options = REST_ALARMS.map((alarm) => ({ value: alarm, label: words.alarms[alarm] }));
const stops = REST_ALARM_STOPS.map((stop) => ({ value: String(stop), label: words.alarmStops[stop] }));

export function RestAlarmRow({ value, onChange }: { value: RestAlarm; onChange: (value: RestAlarm) => void }) {
  const play = () => {
    const context = getAudioContext();
    if (context) playRestAlarm(value, context);
  };
  return (
    <SbBox direction="row" gap="xs" align="end">
      <SbField label={words.restAlarm} className="grow">
        <SbSelect
          value={value}
          options={options}
          onValueChange={(next) => onChange(REST_ALARMS.find((alarm) => alarm === next)!)}
        />
      </SbField>
      <SbIconButton icon="play" variant="secondary" label={words.playAlarm} onClick={play} />
    </SbBox>
  );
}

/** GLOSSARY "Alarm stops after": every rest alarm, the board's too, so it stays available with the sound Off. */
export function AlarmStopRow({ value, onChange }: { value: RestAlarmStop; onChange: (value: RestAlarmStop) => void }) {
  return (
    <SbField label={words.alarmStopsAfter}>
      <SbSelect
        value={String(value)}
        options={stops}
        onValueChange={(next) => onChange(REST_ALARM_STOPS.find((stop) => String(stop) === next)!)}
      />
    </SbField>
  );
}
