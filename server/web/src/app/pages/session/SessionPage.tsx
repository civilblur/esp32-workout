/**
 * The session page (`WebSession.dc.html`, spec "The session page"): a header with IN PROGRESS or NOT STARTED over the
 * routine and its variant switch, then the exercises and the shared form. Wide (the menu rail's width too) the two
 * side by side; medium and phone the list scrolls in the room left and the form stays under it (`SessionForm`). Nothing
 * on it is a draft: leaving ends nothing and asks nothing.
 */
import { useId, useState } from 'react';

import { SbBox, SbPage, SbSegmented, SbText, useSbWidth } from '../../../ds';
import { useOutboxState, useQuickRefresh } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { hrefOf } from '../../router';
import { ServerBanner } from '../../ServerBanner';
import { DumbbellLayer } from './DumbbellLayer';
import { HowToLayer } from './HowToLayer';
import { SessionForm, type SessionLayer } from './SessionForm';
import { SessionList } from './SessionList';
import { useAudioUnlock } from './useAudioUnlock';
import { useRestAlarm } from './useRestAlarm';
import { useSessionModel, type SessionModel, type SessionRoute } from './useSessionModel';
import { useWakeLock } from './useWakeLock';

const words = copy.session;

export function SessionPage({ route }: { route: SessionRoute }) {
  useQuickRefresh();
  const model = useSessionModel(route);
  const wide = useSbWidth() === 'wide';
  useAudioUnlock();
  const { durable } = useOutboxState();
  // Here, not in the form: a change of width draws the form anew, and must not set the alarm anew.
  const { needsTap } = useRestAlarm(model.rest?.endMs ?? null, model.restAlarm, model.restAlarmStopS);
  // The screen stays on: the wake lock over HTTPS, the screen-on video over plain HTTP (F05); nothing is said of it.
  useWakeLock(model.ready && !model.gone);
  // Here, as the alarm: a change of width draws the form anew, and must not close a layer. The exercise it was opened
  // for: should a refresh select another, the layer is gone and USE cannot change that one.
  const [opened, setOpened] = useState<{ layer: SessionLayer; exerciseId: string; unpin: () => void } | null>(null);
  // Waiting for the outbox's first read, or on its way to the dashboard.
  if (!model.ready || model.gone) return null;
  const running = model.session !== null;
  const state = running ? words.inProgress : words.notStarted;
  const exercise = model.rows[model.selected]?.exercise;
  const layer = opened && opened.exerciseId === exercise?.id ? opened.layer : null;
  const openLayer = (next: SessionLayer) => {
    if (!exercise) return;
    // Pinned: a set arriving meanwhile must not move the selection from under the layer.
    setOpened({ layer: next, exerciseId: exercise.id, unpin: model.pin() });
  };
  const close = () => {
    opened?.unpin();
    setOpened(null);
  };
  const formProps = { model, needsTap, tabOnly: !durable, layer, onOpenLayer: openLayer };
  return (
    <SbPage
      // A routine the records don't hold (only a running session's can be missing): its state is the title.
      title={model.title ?? state}
      titleLabel={model.title === null ? undefined : state}
      titleLabelTone={running ? 'accent' : 'description'}
      // Without that label the title would be read out only, below the wide width.
      titlePlacement={model.title === null ? 'bar' : undefined}
      // The chevron alone, to HOME (owner 2026-12-27): on a phone the media bar has the tab bar's place.
      back={{
        label: words.home,
        href: hrefOf({ name: 'dashboard' }),
        ariaLabel: running ? words.homeLabel : words.homeLabelNotStarted,
        labelHidden: true,
      }}
      actions={model.variantNames.length > 0 && <VariantSwitch model={model} wide={wide} />}
      height={wide ? 'auto' : 'full'}
      bodyPx={wide ? undefined : 'none'}
      bodyPy={wide ? undefined : 'none'}
      // The running session's header names it itself; another routine's, not started, keeps the way back to it.
      hidePill={running}
    >
      {wide ? (
        // Two columns at every wide width, the rail's included: the form never wraps under the list (R5).
        // The form as high as its content and stuck under the header, so LOG SET stays in view beside a long list.
        <div data-layout="columns" className="grid grid-cols-[minmax(16rem,22rem)_minmax(0,1fr)] items-start gap-sb-xl">
          <SessionList rows={model.rows} selected={model.selected} onSelect={model.select} wide />
          <SessionForm {...formProps} wide />
        </div>
      ) : (
        <>
          <ServerBanner placement="top" />
          <SessionForm
            {...formProps}
            wide={false}
            list={<SessionList rows={model.rows} selected={model.selected} onSelect={model.select} wide={false} />}
          />
        </>
      )}
      {exercise && model.form && (
        <>
          <HowToLayer exercise={exercise} open={layer === 'howTo'} onClose={close} />
          <DumbbellLayer
            exercise={exercise}
            weightG={model.form.weightG}
            open={layer === 'dumbbell'}
            onClose={close}
            onUse={model.setWeight}
            onStep={model.setWeight}
          />
        </>
      )}
    </SbPage>
  );
}

/** The one variant control, at the header's end: wide under its VARIANT label, else named only when read out. */
function VariantSwitch({ model, wide }: { model: SessionModel; wide: boolean }) {
  const labelId = useId();
  const segmented = (
    <SbSegmented
      label={words.variantLabel}
      aria-labelledby={wide ? labelId : undefined}
      value={String(model.variantIndex)}
      onValueChange={(value) => model.setVariant(Number(value))}
      options={model.variantNames.map((name, index) => ({ value: String(index), label: name }))}
      className="flex-none"
    />
  );
  if (!wide) return segmented;
  return (
    <SbBox direction="column" gap="2xs">
      <SbText id={labelId} variant="label" tone="description">
        {words.variant}
      </SbText>
      {segmented}
    </SbBox>
  );
}
