import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbMediaBar, type SbMediaBarProps } from './SbMediaBar';

export const layer: SbComponentLayer = 'composites';

const base: SbMediaBarProps = {
  label: 'Music',
  title: 'Midnight City',
  artist: 'M83',
  isPlaying: true,
  positionS: 134,
  durationS: 243,
  volumePct: 45,
  isAvailable: true,
  onPrevious: () => {},
  onPlayPause: () => {},
  onNext: () => {},
  onVolume: () => {},
  previousLabel: 'Previous track',
  nextLabel: 'Next track',
  playLabel: 'Pause, playing now, 2:14 of 4:03',
  volumeLabel: 'Volume',
  volumeUnit: '%',
  menuLabel: 'More music controls',
  triggers: [
    { key: 's', label: 'Shuffle playlist' },
    { key: 'w', label: 'Workout music', workoutMusic: true },
  ],
};

export const examples: SbExample[] = [
  // It takes the width of its place: narrow the window for the tablet's and the phone's forms.
  { name: 'playing', render: () => <SbMediaBar {...base} /> },
  {
    name: 'paused',
    render: () => <SbMediaBar {...base} isPlaying={false} playLabel="Play, paused at 2:14 of 4:03" />,
  },
  {
    name: 'a trigger tap being sent',
    render: () => (
      <SbMediaBar
        {...base}
        triggers={[base.triggers![0]!, { ...base.triggers![1]!, busy: true }]}
        status={{ title: 'Workout music', description: 'Sending…', tone: 'description' }}
      />
    ),
  },
  {
    name: 'a trigger tap not run',
    render: () => (
      <SbMediaBar
        {...base}
        triggers={[base.triggers![0]!, { ...base.triggers![1]!, failed: true }]}
        status={{ title: 'Workout music', description: "Home Assistant couldn't run it", tone: 'warning' }}
      />
    ),
  },
  {
    name: 'more than fits: the rest in ⋯',
    render: () => (
      <SbMediaBar
        {...base}
        triggers={[...base.triggers!, { key: 'l', label: 'Lights down' }, { key: 'f', label: 'Fan on' }]}
      />
    ),
  },
  {
    name: 'no media player chosen: the triggers still work',
    render: () => (
      <SbMediaBar
        {...base}
        title=""
        artist=""
        isPlaying={false}
        positionS={null}
        durationS={null}
        volumePct={null}
        isAvailable={false}
        playLabel="Play"
        notice="Choose a media player in Settings"
        noticeHref="#settings"
      />
    ),
  },
  {
    name: 'off: Home Assistant away',
    render: () => (
      <SbMediaBar
        {...base}
        isAvailable={false}
        disabled
        playLabel="Play"
        notice="Can't reach Home Assistant"
        noticeHref="#settings"
      />
    ),
  },
];
