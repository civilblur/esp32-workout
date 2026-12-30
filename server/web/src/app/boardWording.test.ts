/**
 * The words the board and the web both say about the same thing (walk F16, 2026-12-30): read from the board's copy
 * table (`firmware/components/copy`), so a change on one side and not the other fails here. Buttons are upper case on
 * the web (its labels' style) and compared without case.
 */
import { readFileSync } from 'node:fs';
import { join } from 'node:path';

import { copy } from './copy';

const table = readFileSync(
  join(import.meta.dirname, '../../../../firmware/components/copy/include/copy/copy_table.inc'),
  'utf8',
);

/** The board's English words for `id`, with `{0}`, `{1}` filled in. */
function board(id: string, ...values: string[]): string {
  const line = new RegExp(`^COPY\\(${id}, "((?:[^"\\\\]|\\\\.)*)"`, 'm').exec(table);
  if (!line) throw new Error(`no ${id} in the board's copy table`);
  return values.reduce((text, value, i) => text.replaceAll(`{${i}}`, value), line[1]!.replaceAll('\\"', '"'));
}

const words = copy.homeAssistant;

test('SEND TEST and the rest alarm on Home Assistant: the board and the web say the same words', () => {
  expect(words.sendTest.toLowerCase()).toBe(board('rest_alarm_send_test').toLowerCase());
  expect(words.stopTest.toLowerCase()).toBe(board('rest_alarm_stop_test').toLowerCase());
  expect(words.restAlarmSpeaker('Kitchen')).toBe(board('rest_alarm_speaker_line', 'Kitchen'));
  expect(words.restAlarmNotify('Phone')).toBe(board('rest_alarm_notify_line', 'Phone'));
  expect(words.testPlaying('Kitchen')).toBe(board('rest_alarm_playing', 'Kitchen'));
  expect(words.testPlaying('Bedroom and Kitchen', 2)).toBe(board('rest_alarm_playing_speakers', 'Bedroom and Kitchen'));
  expect(words.testSent('Kitchen')).toBe(board('rest_alarm_sent_speaker', 'Kitchen'));
  expect(words.testSent('Bedroom and Kitchen', 2)).toBe(board('rest_alarm_sent_speakers', 'Bedroom and Kitchen'));
  expect(words.testStopped).toBe(board('rest_alarm_stopped'));
});

test('several alarm speakers: named and counted as the board does', () => {
  expect(words.speakersCount(2)).toBe(board('alarm_speakers_count', '2'));
  expect(words.speakerNames(['Bedroom', 'Kitchen'])).toBe(board('alarm_speakers_two', 'Bedroom', 'Kitchen'));
  const comma = board('alarm_speakers_comma');
  expect(words.speakerNames(['Bedroom', 'Hall', 'Kitchen'])).toBe(
    board('alarm_speakers_two', `Bedroom${comma}Hall`, 'Kitchen'),
  );
  expect(words.speakersFull(8)).toBe(board('alarm_speakers_full'));
});
