/**
 * HOW TO · the exercise (`WebSession.dc.html` state `howto`, GLOSSARY "How-to layer"): the picture with NOTE beside it,
 * then STEPS at full width; without a note STEPS stands beside the picture.
 */
import { SbBox, SbLayer, SbText } from '../../../ds';
import type { Exercise } from '../../../model/records';
import { copy } from '../../copy';
import { ExercisePicture } from '../../graphics/ExercisePicture';
import { hrefOf, openInApp } from '../../router';

const words = copy.session.howTo;

/** A typed number at the start of a step: it hangs left of the step's wrapped lines. */
const NUMBERED = /^(\d+[.)])\s+(.*)$/;

export function HowToLayer({ exercise, open, onClose }: { exercise: Exercise; open: boolean; onClose: () => void }) {
  const steps = <Steps exercise={exercise} />;
  return (
    <SbLayer
      open={open}
      title={words.title(exercise.name)}
      aria-label={words.label(exercise.name)}
      closeLabel={words.close}
      onClose={onClose}
    >
      <SbBox data-part="top" direction="row" gap="md" align="start">
        <div className="flex-none border border-sb-outline">
          <ExercisePicture
            slug={exercise.picture}
            uploadId={exercise.pictureUpload}
            primary={exercise.primary}
            secondary={exercise.secondary}
            size={120}
            label={exercise.name}
          />
        </div>
        {exercise.note ? (
          <SbBox direction="column" gap="2xs" className="min-w-0">
            <SbText variant="label" tone="description">
              {words.note}
            </SbText>
            <SbText variant="body" className="wrap-anywhere">
              {exercise.note}
            </SbText>
          </SbBox>
        ) : (
          steps
        )}
      </SbBox>
      {exercise.note && steps}
    </SbLayer>
  );
}

function Steps({ exercise }: { exercise: Exercise }) {
  const lines = exercise.how
    .split('\n')
    .map((line) => line.trim())
    .filter((line) => line !== '');
  const href = hrefOf({ name: 'exercise', id: exercise.id });
  return (
    <SbBox direction="column" gap="2xs" className="min-w-0">
      <SbText variant="label" tone="description">
        {words.steps}
      </SbText>
      {lines.length === 0 ? (
        <>
          <SbText variant="body">{words.noSteps}</SbText>
          <a
            href={href}
            onClick={(event) => openInApp(href, event)}
            className="sb-state-layer flex h-11 items-center self-start border border-sb-outline px-sb-md"
          >
            <SbText variant="label" size="sm">
              {words.editSteps}
            </SbText>
          </a>
        </>
      ) : (
        <ol className="flex list-none flex-col gap-sb-xs">
          {lines.map((line, index) => {
            const [, number, text] = NUMBERED.exec(line) ?? [];
            return (
              <li key={index} className="flex gap-sb-xs">
                {number && (
                  <SbText variant="body" tone="description" className="w-6 flex-none tabular-nums">
                    {number}
                  </SbText>
                )}
                <SbText variant="body" className="min-w-0 wrap-anywhere">
                  {text ?? line}
                </SbText>
              </li>
            );
          })}
        </ol>
      )}
    </SbBox>
  );
}
