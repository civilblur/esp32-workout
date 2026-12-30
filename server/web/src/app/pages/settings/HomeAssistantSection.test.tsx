import { act, cleanup, screen, within } from '@testing-library/react';

import { ApiError } from '../../../api/client';
import type { HaStatusReply } from '../../../api/types';
import { SEED_HA_SETTINGS_ID } from '../../../model/records';
import { copy } from '../../copy';
import {
  chosen,
  fakeHa,
  haRecord,
  liveStatus,
  loggedOut,
  openHa,
  picker,
  saveButton,
  section,
  alarmSection,
  status,
  words,
} from './renderHa.test-helper';
import { pick } from '../../../../test/select';

const refusal = (http: number, code: string, detail = '') => new ApiError(http, code, detail);
const field = (name: string) => within(section()).getByLabelText(name);
const button = (name: string) => within(section()).getByRole('button', { name });
const alarmButton = (name: string) => within(alarmSection()).getByRole('button', { name });
const optionRows = () =>
  screen.getAllByRole('option').map((row) => row.querySelector('[data-part="label"]')?.textContent ?? '');

/** Types the login and presses LOG IN. */
async function logIn(user: Awaited<ReturnType<typeof openHa>>['user'], url = '192.168.1.20') {
  await user.type(field(words.url), url);
  await user.type(field(words.username), 'anna');
  await user.type(field(words.password), 'secret pw');
  await user.click(button(words.logIn));
}

test('connected: STATUS, URL, USER NAME, LOG OUT and the lists', async () => {
  await openHa();
  const ha = section();
  expect(within(ha).getByText(words.statuses.connected)).toBeInTheDocument();
  expect(within(ha).getByText('http://192.168.1.20:8123')).toBeInTheDocument();
  expect(within(ha).getByText('anna')).toBeInTheDocument();
  expect(button(words.logOut)).toBeEnabled();
  expect(within(ha).getByText(words.updated('07:30'))).toBeInTheDocument();
  expect(picker(words.mediaPlayer)).toHaveTextContent('Living room speaker');
  expect(picker(words.mediaVolumeLevel)).toHaveTextContent(words.sameAsVolume);
  expect(picker(words.mediaPlayer)).toBeEnabled();
  expect(within(ha).queryByRole('form')).toBeNull();
});

test('logged out shows the form; the pickers show the stored names under "log in first", off', async () => {
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(loggedOut) }) });
  expect(within(section()).getByText(words.statuses.logged_out)).toBeInTheDocument();
  expect(screen.getByRole('form', { name: words.loginForm })).toBeInTheDocument();
  expect(field(words.url)).toHaveAttribute('placeholder', '192.168.1.20');
  expect(field(words.password)).toHaveAttribute('type', 'password');
  expect(within(section()).getByText(words.logInFirst)).toBeInTheDocument();
  expect(picker(words.mediaPlayer)).toHaveTextContent('Living room speaker');
  expect(picker(words.mediaPlayer)).toBeDisabled();
  expect(within(section()).queryByRole('button', { name: words.logOut })).toBeNull();
  expect(within(section()).queryByText(words.updated('07:30'))).toBeNull();
});

test('LOG IN sends the login, empties the password and reads the status again', async () => {
  let reply: HaStatusReply = loggedOut;
  const ha = fakeHa({ status: vi.fn(() => Promise.resolve(reply)) });
  const { user } = await openHa({ ha });
  reply = status();
  await logIn(user);
  expect(ha.login).toHaveBeenCalledWith('192.168.1.20', 'anna', 'secret pw');
  expect(ha.status).toHaveBeenCalledTimes(2);
  expect(within(section()).getByText(words.statuses.connected)).toBeInTheDocument();
  expect(screen.queryByRole('form', { name: words.loginForm })).toBeNull();
});

test('two_factor shows TWO-FACTOR CODE; wrong_code keeps the step; VERIFY logs in', async () => {
  let reply: HaStatusReply = loggedOut;
  const sendCode = vi
    .fn()
    .mockRejectedValueOnce(refusal(401, 'wrong_code'))
    .mockImplementationOnce(() => {
      reply = status();
      return Promise.resolve({ result: 'logged_in' });
    });
  const ha = fakeHa({
    status: () => Promise.resolve(reply),
    login: vi.fn(() => Promise.resolve({ result: 'two_factor' as const })),
    sendCode,
  });
  const { user } = await openHa({ ha });
  await logIn(user);
  const form = screen.getByRole('form', { name: words.codeForm });
  expect(within(form).getByText(words.codeHint)).toBeInTheDocument();
  await user.type(within(form).getByLabelText(words.code), '482913');
  await user.click(within(form).getByRole('button', { name: words.verify }));
  expect(sendCode).toHaveBeenLastCalledWith('482913');
  expect(within(form).getByText(words.wrongCode)).toBeInTheDocument();
  expect(within(form).getByLabelText(words.code)).toHaveValue('482913');
  await user.click(within(form).getByRole('button', { name: words.verify }));
  expect(within(section()).getByText(words.statuses.connected)).toBeInTheDocument();
});

test('login_expired on the code step goes back to the form with its line; CANCEL goes back too', async () => {
  const ha = fakeHa({
    status: () => Promise.resolve(loggedOut),
    login: vi.fn(() => Promise.resolve({ result: 'two_factor' as const })),
    sendCode: vi.fn(() => Promise.reject(refusal(410, 'login_expired'))),
  });
  const { user } = await openHa({ ha });
  await logIn(user);
  await user.type(screen.getByLabelText(words.code), '1');
  await user.click(button(words.verify));
  expect(screen.getByRole('form', { name: words.loginForm })).toBeInTheDocument();
  expect(within(section()).getByText(words.loginExpired)).toBeInTheDocument();
  await logIn(user);
  await user.click(button(words.cancel));
  expect(screen.getByRole('form', { name: words.loginForm })).toBeInTheDocument();
});

test.each([
  [refusal(401, 'wrong_login'), '192.168.1.20', words.wrongLogin],
  [refusal(403, 'user_not_allowed'), '192.168.1.20', words.notAllowed],
  [refusal(422, 'bad_url'), 'http://', words.badUrl],
  [refusal(503, 'ha_unreachable'), '192.168.1.20', words.cantReach],
  [refusal(503, 'ha_unreachable'), 'homeassistant.local', words.cantReachLocal('homeassistant.local')],
  [refusal(502, 'tls_untrusted'), '192.168.1.20', words.certificate],
  [refusal(502, 'ha_refused', 'Bad gateway'), '192.168.1.20', words.refused('Bad gateway')],
  [refusal(502, 'ha_refused'), '192.168.1.20', words.loginFailed],
  [refusal(409, 'login_running'), '192.168.1.20', words.loginFailed],
  [refusal(500, 'save_failed'), '192.168.1.20', words.notSaved],
  [refusal(0, 'offline'), '192.168.1.20', copy.login.offline],
])('a refused login (%s) says why', async (error, url, line) => {
  const ha = fakeHa({ status: () => Promise.resolve(loggedOut), login: vi.fn(() => Promise.reject(error)) });
  const { user } = await openHa({ ha });
  await logIn(user, url);
  expect(within(section()).getByRole('alert')).toHaveTextContent(line);
  expect(field(words.password)).toHaveValue('');
  expect(field(words.username)).toHaveValue('anna');
});

test('a plain 503 has no .local hint', async () => {
  const ha = fakeHa({
    status: () => Promise.resolve(loggedOut),
    login: vi.fn(() => Promise.reject(refusal(503, 'ha_unreachable'))),
  });
  const { user } = await openHa({ ha });
  await logIn(user, '192.168.1.20');
  expect(within(section()).getByRole('alert')).toHaveTextContent(/^Can't reach Home Assistant$/);
});

test('LOG OUT asks first, then logs out and reads the status again', async () => {
  let reply = status();
  const ha = fakeHa({
    status: vi.fn(() => Promise.resolve(reply)),
    logout: vi.fn(() => {
      reply = loggedOut;
      return Promise.resolve();
    }),
  });
  const { user } = await openHa({ ha });
  await user.click(button(words.logOut));
  const dialog = screen.getByRole('alertdialog', { name: words.logOutTitle });
  expect(dialog).toHaveAccessibleDescription(words.logOutBody);
  await user.click(within(dialog).getByRole('button', { name: words.logOut }));
  expect(ha.logout).toHaveBeenCalledOnce();
  expect(screen.getByRole('form', { name: words.loginForm })).toBeInTheDocument();
});

test('erase_failed: logged out, with the plain note at the top of the form', async () => {
  let reply = status();
  const ha = fakeHa({
    status: () => Promise.resolve(reply),
    logout: vi.fn(() => {
      reply = loggedOut;
      return Promise.reject(refusal(500, 'erase_failed'));
    }),
  });
  const { user } = await openHa({ ha });
  await user.click(button(words.logOut));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.logOut }));
  expect(within(section()).getByText(words.eraseFailed)).toBeInTheDocument();
});

test('the env login: LOGIN says so, no form and no LOG OUT', async () => {
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(status({ from_env: true })) }) });
  expect(within(section()).getByText(words.logins.env)).toBeInTheDocument();
  expect(within(section()).queryByRole('button', { name: words.logOut })).toBeNull();
  expect(screen.queryByRole('form', { name: words.loginForm })).toBeNull();
});

test.each([
  ['wrong_login', words.envReasons.wrong_login, words.envFixLogin],
  ['two_factor', words.envReasons.two_factor, words.envFixTwoFactor],
  ['ha_unreachable', words.envReasons.ha_unreachable, words.envFixUrl],
  ['tls_untrusted', words.envReasons.tls_untrusted, words.envFixCertificate],
  ['bad_url', words.envReasons.bad_url, words.envFixBadUrl],
])('a refused env login (%s): the reason alone in warn, then what to do', async (code, reason, fix) => {
  const reply = status({ status: 'logged_out', from_env: true, env_error: code });
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(reply) }) });
  expect(within(section()).getByRole('alert')).toHaveTextContent(new RegExp(`^${reason}$`));
  expect(within(section()).getByText(fix)).toBeInTheDocument();
  // Only TRY AGAIN's refusals keep the form behind SWITCH USER; the others open it (HaLogin.test.tsx).
  expect(within(section()).queryByText(words.logInFirst)).toBeNull();
  expect(picker(words.mediaPlayer)).toBeDisabled();
});

test('unreachable: the pickers keep their stored names, off, with no line of their own', async () => {
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(status({ status: 'unreachable' })) }) });
  expect(within(section()).getByText(words.statuses.unreachable)).toBeInTheDocument();
  expect(picker(words.mediaPlayer)).toBeDisabled();
  expect(picker(words.mediaPlayer)).toHaveTextContent('Living room speaker');
  expect(within(section()).queryByText(words.logInFirst)).toBeNull();
});

test('a picker lists names, entity ids under them, states at the end, NONE first', async () => {
  const { user } = await openHa();
  await user.click(picker(words.mediaPlayer));
  expect(optionRows()).toEqual([
    words.none,
    'Bedroom speaker',
    'Kitchen speaker',
    'Living room speaker',
    'Office speaker',
  ]);
  const living = screen.getByRole('option', { name: /Living room speaker/ });
  expect(living).toHaveAttribute('aria-selected', 'true');
  expect(living).toHaveTextContent('media_player.living_room');
  expect(living).toHaveTextContent(words.states.playing!);
});

test('the media player list: type to filter, ACTIVE and AVAILABLE', async () => {
  const { user } = await openHa();
  await user.click(picker(words.mediaPlayer));
  await user.keyboard('kitch');
  expect(optionRows()).toEqual(['Kitchen speaker']);
  await user.clear(screen.getByRole('combobox', { name: 'Search' }));
  await user.click(screen.getByRole('radio', { name: words.playerKinds.active }));
  expect(optionRows()).toEqual(['Living room speaker']);
  await user.click(screen.getByRole('radio', { name: words.playerKinds.available }));
  expect(optionRows()).toEqual(['Bedroom speaker', 'Kitchen speaker', 'Living room speaker']);
});

test('picking a media player and SAVE make one ha_settings write with the other keys kept', async () => {
  const { user, written } = await openHa();
  await user.click(picker(words.mediaPlayer));
  await user.click(screen.getByRole('option', { name: /Kitchen speaker/ }));
  expect(picker(words.mediaPlayer)).toHaveTextContent('Kitchen speaker');
  await user.click(saveButton());
  expect(written()).toEqual([
    [
      expect.objectContaining({
        id: SEED_HA_SETTINGS_ID,
        kind: 'ha_settings',
        hidden: false,
        data: {
          ...chosen,
          media_player: { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
          // An older record gains the media entities as null: the media player.
          media_control: null,
          media_volume: null,
          media_volume_level: null,
          rest_alarm_speaker: null,
          rest_alarm_speakers: [],
        },
      }),
    ],
  ]);
  expect(saveButton()).toBeDisabled();
});

test('PLAYBACK CONTROL, VOLUME CONTROL and VOLUME LEVEL sit with MEDIA PLAYER, read Same as …, and save their own', async () => {
  const { user, written } = await openHa();
  expect(picker(words.mediaControl)).toHaveTextContent(words.sameAsPlayer);
  expect(picker(words.mediaVolume)).toHaveTextContent(words.sameAsPlayer);
  expect(picker(words.mediaVolumeLevel)).toHaveTextContent(words.sameAsVolume);
  // MEDIA: a group of their own, in their order.
  const row = picker(words.mediaPlayer).closest('.grid')!;
  expect(within(row as HTMLElement).getAllByRole('combobox')).toHaveLength(4);
  await user.click(picker(words.mediaControl));
  // The pinned first item names the player it stands for.
  expect(optionRows()[0]).toBe(words.sameAsPlayer);
  expect(screen.getAllByRole('option')[0]).toHaveTextContent('Living room speaker');
  await user.click(screen.getByRole('option', { name: /Kitchen speaker/ }));
  await user.click(picker(words.mediaVolume));
  await user.click(screen.getByRole('option', { name: /Office speaker/ }));
  // VOLUME LEVEL's pinned item names the volume control it stands for now.
  await user.click(picker(words.mediaVolumeLevel));
  expect(optionRows()[0]).toBe(words.sameAsVolume);
  expect(screen.getAllByRole('option')[0]).toHaveTextContent('Office speaker');
  await user.click(screen.getByRole('option', { name: /Kitchen speaker/ }));
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({
    media_player: chosen.media_player,
    media_control: { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
    media_volume: { entity_id: 'media_player.office', name: 'Office speaker' },
    media_volume_level: { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
  });
});

test('a new media player with the controls empty: their first item names it, and they follow it', async () => {
  const { user, written } = await openHa();
  await user.click(picker(words.mediaPlayer));
  await user.click(screen.getByRole('option', { name: /Kitchen speaker/ }));
  expect(picker(words.mediaControl)).toHaveTextContent(words.sameAsPlayer);
  await user.click(picker(words.mediaControl));
  expect(screen.getAllByRole('option')[0]).toHaveTextContent('Kitchen speaker');
  await user.keyboard('{Escape}');
  expect(within(alarmSection()).getByText(words.restAlarmSpeaker('Kitchen speaker'))).toBeInTheDocument();
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({ media_control: null, media_volume: null, rest_alarm_speaker: null });
});

test('Same as media player empties PLAYBACK CONTROL again; with no media player both read None', async () => {
  const control = { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' };
  const { user, written } = await openHa({ records: [haRecord({ ...chosen, media_control: control })] });
  expect(picker(words.mediaControl)).toHaveTextContent('Kitchen speaker');
  await user.click(picker(words.mediaControl));
  await user.click(screen.getAllByRole('option')[0]!);
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({ media_control: null });
  cleanup();
  // No media player: None and off, whatever is stored (kept for when one is picked).
  await openHa({ records: [haRecord({ ...chosen, media_player: null, media_control: control })] });
  expect(picker(words.mediaControl)).toHaveTextContent(words.none);
  expect(picker(words.mediaControl)).toBeDisabled();
  expect(picker(words.mediaVolume)).toHaveTextContent(words.none);
  expect(picker(words.mediaVolumeLevel)).toHaveTextContent(words.none);
});

test('Off clears the light; the notify action (REST ALARM, with NOTIFY) is written as its id', async () => {
  const { user, written } = await openHa();
  await user.click(picker(words.referenceLight));
  await user.click(screen.getByRole('option', { name: new RegExp(`^${words.lightOff}`) }));
  // No light: RELATIVE BRIGHTNESS reads Off (the board's row), LIGHT'S STRONGEST and THIS SCREEN are off.
  expect(picker(words.referenceLight)).toHaveTextContent(words.lightOff);
  expect(within(section()).getByRole('button', { name: words.raiseMax })).toBeDisabled();
  expect(within(section()).getByRole('checkbox', { name: words.dimWithLight })).toBeDisabled();
  // NOTIFY ACTION stands beside the choice only with NOTIFY (owner 2026-12-29: it is the rest alarm's).
  expect(screen.queryByRole('combobox', { name: words.notifyAction })).toBeNull();
  const alarm = within(alarmSection()).getByRole('radiogroup', { name: words.restAlarm });
  await user.click(within(alarm).getByRole('radio', { name: words.restAlarms.notify }));
  await user.click(picker(words.notifyAction));
  expect(optionRows()).toEqual([words.none, words.notifyDefault, 'Phone']);
  await user.click(screen.getByRole('option', { name: new RegExp(words.notifyDefault) }));
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({
    reference_light: null,
    notify_action: 'notify.notify',
    ha_rest_alarm: 'notify',
  });
});

test('THIS SCREEN says it is this browser only and applies now', async () => {
  localStorage.clear();
  const { user } = await openHa();
  const box = within(section()).getByRole('checkbox', { name: words.dimWithLight });
  expect(box).toBeEnabled();
  expect(box).toHaveAccessibleDescription(words.thisBrowserOnly);
  await user.click(box);
  expect(localStorage.getItem('workout.dimWithLight')).toBe('on');
  localStorage.clear();
});

test("LIGHT'S STRONGEST steps by 5 % and saves with the choices; its caption carries the unit", async () => {
  const { user, written } = await openHa();
  expect(within(section()).getByText(words.referenceMaxCaption)).toBeInTheDocument();
  expect(within(section()).getByRole('spinbutton', { name: words.referenceMax })).toHaveAttribute('aria-valuetext', '70 %');
  await user.click(button(words.raiseMax));
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({ reference_max_pct: 75 });
});

test('the rest alarm on Home Assistant: OFF, NOTIFY or SPEAKER and its line; no voice', async () => {
  const { user, written } = await openHa();
  const alarm = within(alarmSection()).getByRole('radiogroup', { name: words.restAlarm });
  expect(within(alarm).getByRole('radio', { name: words.restAlarms.speaker })).toBeChecked();
  expect(within(alarmSection()).getByText(words.restAlarmSpeaker('Living room speaker'))).toBeInTheDocument();
  expect(within(alarmSection()).queryByText(/voice/i)).toBeNull();
  await user.click(within(alarm).getByRole('radio', { name: words.restAlarms.notify }));
  expect(within(alarmSection()).getByText(words.restAlarmNotify('Phone'))).toBeInTheDocument();
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({ ha_rest_alarm: 'notify' });
});

test('not connected, NOTIFY and SPEAKER say nothing is sent until it is, not where it would go', async () => {
  for (const reply of [status({ status: 'unreachable' }), status({ status: 'logged_out' })]) {
    await openHa({ ha: fakeHa({ status: () => Promise.resolve(reply) }) });
    expect(within(alarmSection()).getByText(words.restAlarmNotConnected)).toBeInTheDocument();
    expect(within(alarmSection()).queryByText(words.restAlarmSpeaker('Living room speaker'))).toBeNull();
    cleanup();
  }
  // Not even what is missing: its picker is off.
  await openHa({
    ha: fakeHa({ status: () => Promise.resolve(status({ status: 'unreachable' })) }),
    records: [haRecord({ ha_rest_alarm: 'speaker' })],
  });
  expect(within(alarmSection()).getByText(words.restAlarmNotConnected)).toBeInTheDocument();
  expect(within(alarmSection()).queryByText(words.pickSpeaker)).toBeNull();
});

test('a missing target is said in warn', async () => {
  await openHa({ records: [haRecord({ ha_rest_alarm: 'speaker' })] });
  const line = within(alarmSection()).getByRole('alert');
  expect(line).toHaveTextContent(words.pickSpeaker);
  expect(line).toHaveClass('text-sb-warning');
});

test('UPDATE LISTS fetches every list again', async () => {
  const ha = fakeHa();
  const { user } = await openHa({ ha });
  vi.mocked(ha.options).mockClear();
  await user.click(screen.getByRole('button', { name: words.updateListsLabel('07:30') }));
  const kinds = vi.mocked(ha.options).mock.calls.map(([kind, refresh]) => `${kind}:${String(refresh)}`);
  expect(kinds.sort()).toEqual(
    ['action', 'light', 'media_player', 'notify', 'presence'].map((kind) => `${kind}:true`),
  );
});

test('an empty list and a failed one say so in place of the rows; TRY AGAIN loads it again', async () => {
  const options = vi.fn((kind: string) =>
    kind === 'light'
      ? Promise.resolve({ options: [], fetched_at_ms: 1 })
      : kind === 'presence'
        ? Promise.reject(refusal(503, 'ha_unreachable'))
        : Promise.resolve({ options: [], fetched_at_ms: 1 }),
  );
  const { user } = await openHa({ ha: fakeHa({ options }) });
  await user.click(picker(words.referenceLight));
  expect(screen.getByText(words.empty)).toBeInTheDocument();
  await user.keyboard('{Escape}');
  await user.click(picker(words.presenceSensor));
  expect(screen.getByText(words.cantReach)).toBeInTheDocument();
  options.mockClear();
  await user.click(screen.getByRole('button', { name: words.tryAgain }));
  await act(async () => {});
  expect(options).toHaveBeenCalledWith('presence', true);
});

test('a status that never came says so, and RETRY reads it again', async () => {
  const statusCall = vi.fn().mockRejectedValueOnce(refusal(0, 'offline')).mockResolvedValue(status());
  const { user } = await openHa({ ha: fakeHa({ status: statusCall }) });
  expect(within(section()).getByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(picker(words.mediaPlayer)).toBeDisabled();
  await user.click(button(copy.banner.retry));
  expect(within(section()).getByText(words.statuses.connected)).toBeInTheDocument();
});

test('a failed LOG OUT closes the confirm and says so in the section', async () => {
  const ha = fakeHa({ logout: vi.fn(() => Promise.reject(refusal(500, 'internal'))) });
  const { user } = await openHa({ ha });
  await user.click(button(words.logOut));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.logOut }));
  expect(screen.queryByRole('alertdialog')).toBeNull();
  expect(within(section()).getByRole('alert')).toHaveTextContent(copy.settings.failed);
  expect(within(section()).getByText(words.statuses.connected)).toBeInTheDocument();
});

test('a status read that fails after an answer says so above what was shown', async () => {
  const statusCall = vi.fn().mockResolvedValueOnce(status()).mockRejectedValue(refusal(0, 'offline'));
  const { user } = await openHa({ ha: fakeHa({ status: statusCall }) });
  await user.click(button(words.logOut));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.logOut }));
  expect(within(section()).getByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(within(section()).getByRole('button', { name: copy.banner.retry })).toBeInTheDocument();
});

test('a stored voice is ignored and kept as it was', async () => {
  const { user, written } = await openHa();
  await user.click(screen.getByRole('radio', { name: words.restAlarms.notify }));
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({
    ha_rest_alarm: 'notify',
    ha_rest_alarm_voice: { entity_id: 'tts.piper', name: 'Piper' },
  });
});

const sendTest = () => within(alarmSection()).queryByRole('button', { name: /^Play .* now$/ });

test('SEND TEST plays REST ALARM\'s sound (as edited) on the media player through the server', async () => {
  let answer: () => void = () => {};
  const restAlarmTest = vi.fn(() => new Promise<void>((resolve) => (answer = resolve)));
  const { user } = await openHa({ ha: fakeHa({ restAlarmTest }) });
  const test = sendTest();
  expect(test).toHaveAccessibleName(words.sendTestLabel('Chime', 'Living room speaker'));
  expect(test).toHaveTextContent(words.sendTest);
  // REST ALARM's choices as edited, not yet saved: Triple beep; a short test whatever ALARM STOPS AFTER says (owner
  // 2026-12-29: "keep the test short only then like 3s or so").
  await pick(user, screen.getByRole('combobox', { name: copy.settings.sound }), 'Triple beep');
  await pick(user, screen.getByRole('combobox', { name: copy.settings.alarmStopsAfter }), '30 s');
  await user.click(sendTest()!);
  expect(restAlarmTest).toHaveBeenCalledWith({
    entity_ids: ['media_player.living_room'],
    sound: 'triple_beep',
    seconds: 3,
  });
  await act(async () => answer());
  // GLOSSARY "Stop test": it rings now.
  expect(within(alarmSection()).getByText(words.testPlaying('Living room speaker'))).toBeInTheDocument();
  expect(alarmButton(words.stopTestLabel('Living room speaker'))).toHaveTextContent(words.stopTest);
});

// Owner 2026-12-29: "Allow to also stop the send test while it is still running".
test('STOP TEST while the test sound rings stops it on every speaker; Stopped. and SEND TEST again', async () => {
  const restAlarmTest = vi.fn(() => Promise.resolve());
  let stopped: () => void = () => {};
  const restAlarmTestStop = vi.fn(() => new Promise<void>((resolve) => (stopped = resolve)));
  const speakers = [
    { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
    { entity_id: 'media_player.bedroom', name: 'Bedroom speaker' },
  ];
  const { user } = await openHa({
    ha: fakeHa({ restAlarmTest, restAlarmTestStop }),
    records: [haRecord({ ...chosen, rest_alarm_speakers: speakers })],
  });
  await user.click(sendTest()!);
  const names = 'Bedroom speaker and Kitchen speaker';
  const stop = alarmButton(words.stopTestLabel(names));
  await user.click(stop);
  expect(restAlarmTestStop).toHaveBeenCalledWith({ entity_ids: ['media_player.kitchen', 'media_player.bedroom'] });
  await act(async () => stopped());
  expect(within(alarmSection()).getByText(words.testStopped)).toBeInTheDocument();
  expect(sendTest()).toHaveAccessibleName(words.sendTestLabel('Chime', names));
});

test('left to ring, SEND TEST comes back after its 3 s with Sent to …', async () => {
  let answer: () => void = () => {};
  const restAlarmTest = vi.fn(() => new Promise<void>((resolve) => (answer = resolve)));
  const { user } = await openHa({ ha: fakeHa({ restAlarmTest }) });
  await user.click(sendTest()!);
  vi.useFakeTimers();
  try {
    await act(async () => answer());
    expect(within(alarmSection()).getByText(words.testPlaying('Living room speaker'))).toBeInTheDocument();
    await act(async () => vi.advanceTimersByTime(2_900));
    expect(alarmButton(words.stopTestLabel('Living room speaker'))).toBeInTheDocument();  // still ringing
    await act(async () => vi.advanceTimersByTime(100));  // the test's 3 s, not ALARM STOPS AFTER's 10
    expect(within(alarmSection()).getByText(words.testSent('Living room speaker'))).toBeInTheDocument();
    expect(sendTest()).not.toBeNull();
  } finally {
    vi.useRealTimers();
  }
});

test('an edit while the test rings keeps STOP TEST for the speakers it plays on', async () => {
  const restAlarmTestStop = vi.fn(() => Promise.resolve());
  const speakers = [
    { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
    { entity_id: 'media_player.bedroom', name: 'Bedroom speaker' },
  ];
  const { user } = await openHa({
    ha: fakeHa({ restAlarmTestStop }),
    records: [haRecord({ ...chosen, rest_alarm_speakers: speakers })],
  });
  await user.click(sendTest()!);
  const names = 'Bedroom speaker and Kitchen speaker';
  expect(within(alarmSection()).getByText(words.testPlaying(names, 2))).toBeInTheDocument();
  expect(words.testPlaying(names, 2)).toContain('The speakers may not');
  await pick(user, screen.getByRole('combobox', { name: copy.settings.sound }), 'Bell');
  await user.click(picker(words.alarmSpeakers));
  await user.click(screen.getAllByRole('option')[0]!);  // Same as media player
  await user.keyboard('{Escape}');
  await user.click(alarmButton(words.stopTestLabel(names)));
  expect(restAlarmTestStop).toHaveBeenCalledWith({ entity_ids: ['media_player.kitchen', 'media_player.bedroom'] });
});

test('STOP TEST refused says why and stays while the sound may still ring', async () => {
  const restAlarmTestStop = vi.fn(() => Promise.reject(refusal(503, 'ha_unreachable')));
  const { user } = await openHa({ ha: fakeHa({ restAlarmTestStop }) });
  await user.click(sendTest()!);
  await user.click(alarmButton(words.stopTestLabel('Living room speaker')));
  expect(within(alarmSection()).getByRole('alert')).toHaveTextContent(words.cantReach);
  expect(alarmButton(words.stopTestLabel('Living room speaker'))).toBeEnabled();
});

test.each([
  [refusal(502, 'ha_refused', 'Bad Request'), words.testNotRun, true],
  [refusal(503, 'ha_unreachable'), words.cantReach, true],
  [refusal(409, 'no_public_url'), words.testNoPublicUrl, true],
  [refusal(429, 'rate_limited'), words.testTooSoon, false],
  [refusal(409, 'ha_logged_out'), words.logInFirst, false],
])('SEND TEST refused (%s) says why', async (error, text, warn) => {
  const restAlarmTest = vi.fn(() => Promise.reject(error));
  const { user } = await openHa({ ha: fakeHa({ restAlarmTest }) });
  await user.click(sendTest()!);
  const line = within(alarmSection()).getByText(text);
  if (warn) expect(line.closest('[role="alert"]')).not.toBeNull();
  else expect(line.closest('[role="alert"]')).toBeNull();
});

test('no SEND TEST while something is missing; the line says what', async () => {
  // REST ALARM Off: no sound to play.
  const { user } = await openHa();
  await pick(user, screen.getByRole('combobox', { name: copy.settings.sound }), 'Off');
  expect(within(alarmSection()).getByRole('alert')).toHaveTextContent(words.pickSound);
  expect(sendTest()).toBeNull();
  cleanup();
  // No media player.
  await openHa({ records: [haRecord({ ha_rest_alarm: 'speaker' })] });
  expect(within(alarmSection()).getByRole('alert')).toHaveTextContent(words.pickSpeaker);
  expect(sendTest()).toBeNull();
  cleanup();
  // Not connected.
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(status({ status: 'unreachable' })) }) });
  expect(within(alarmSection()).getByText(words.restAlarmNotConnected)).toBeInTheDocument();
  expect(sendTest()).toBeNull();
  cleanup();
  // NOTIFY: the device's SEND TEST only.
  await openHa({ records: [haRecord({ ...chosen, ha_rest_alarm: 'notify' })] });
  expect(sendTest()).toBeNull();
});

// Owner 2026-12-29: "allow to select multiple speakers as multi-select checkbox in the dropdown".
test('ALARM SPEAKERS shows with SPEAKER and ticks several; the line names them; SEND TEST plays on each', async () => {
  const restAlarmTest = vi.fn(() => Promise.resolve());
  const { user, written } = await openHa({ ha: fakeHa({ restAlarmTest }) });
  expect(picker(words.alarmSpeakers)).toHaveTextContent(words.sameAsPlayer);
  expect(within(alarmSection()).getByText(words.restAlarmSpeaker('Living room speaker'))).toBeInTheDocument();
  await user.click(picker(words.alarmSpeakers));
  expect(screen.getByRole('listbox')).toHaveAttribute('aria-multiselectable', 'true');
  expect(screen.queryByRole('radiogroup', { name: words.kinds })).toBeNull();  // no ALL / ACTIVE / AVAILABLE
  expect(screen.getAllByRole('option')[0]).toHaveAttribute('aria-selected', 'true');  // Same as media player
  await user.click(screen.getByRole('option', { name: /Kitchen speaker/ }));
  await user.click(screen.getByRole('option', { name: /Bedroom speaker/ }));  // the list stayed open
  expect(screen.getByRole('option', { name: /Kitchen speaker/ })).toHaveAttribute('aria-selected', 'true');
  expect(screen.getAllByRole('option')[0]).toHaveAttribute('aria-selected', 'false');
  await user.keyboard('{Escape}');
  expect(picker(words.alarmSpeakers)).toHaveTextContent(words.speakersCount(2));
  expect(picker(words.alarmSpeakers)).toHaveTextContent('Bedroom speaker and Kitchen speaker');  // read out
  const names = 'Bedroom speaker and Kitchen speaker';
  expect(within(alarmSection()).getByText(words.restAlarmSpeaker(names))).toBeInTheDocument();
  expect(sendTest()).toHaveAccessibleName(words.sendTestLabel('Chime', names));
  await user.click(sendTest()!);
  expect(restAlarmTest).toHaveBeenCalledWith({
    entity_ids: ['media_player.kitchen', 'media_player.bedroom'],
    sound: 'chime',
    seconds: 3,
  });
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({
    // The first for a board from before, then the list.
    rest_alarm_speaker: { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
    rest_alarm_speakers: [
      { entity_id: 'media_player.kitchen', name: 'Kitchen speaker' },
      { entity_id: 'media_player.bedroom', name: 'Bedroom speaker' },
    ],
  });
  // Same as media player unticks all.
  await user.click(picker(words.alarmSpeakers));
  await user.click(screen.getAllByRole('option')[0]!);
  await user.keyboard('{Escape}');
  expect(picker(words.alarmSpeakers)).toHaveTextContent(words.sameAsPlayer);
  // NOTIFY: no ALARM SPEAKERS.
  await user.click(within(alarmSection()).getByRole('radio', { name: words.restAlarms.notify }));
  expect(screen.queryByRole('combobox', { name: words.alarmSpeakers })).toBeNull();
});

test('ALARM SPEAKERS at the most: the rest are off and the list says why', async () => {
  const eight = Array.from({ length: 8 }, (_, n) => ({ entity_id: `media_player.s${n}`, name: `Speaker ${n}` }));
  const { user } = await openHa({ records: [haRecord({ ...chosen, rest_alarm_speakers: eight })] });
  expect(picker(words.alarmSpeakers)).toHaveTextContent(words.speakersCount(8));
  await user.click(picker(words.alarmSpeakers));
  expect(screen.getByText(words.speakersFull(8))).toBeInTheDocument();
  expect(screen.getByRole('option', { name: /Kitchen speaker/ })).toHaveAttribute('aria-disabled', 'true');
  expect(screen.getAllByRole('option')[0]).not.toHaveAttribute('aria-disabled');  // Same as media player still unticks all
});

test('an Alarm speaker plays without a media player', async () => {
  await openHa({
    records: [
      haRecord({ ...chosen, media_player: null, rest_alarm_speaker: { entity_id: 'media_player.bedroom', name: 'Bed' } }),
    ],
  });
  expect(within(alarmSection()).getByText(words.restAlarmSpeaker('Bed'))).toBeInTheDocument();
  expect(sendTest()).not.toBeNull();
});

test('a change after SEND TEST hides its answer', async () => {
  // A ringing test keeps its STOP TEST through an edit (above); an answer that is over is about the old choices.
  const restAlarmTest = vi.fn(() => Promise.reject(refusal(502, 'ha_refused', 'Bad Request')));
  const { user } = await openHa({ ha: fakeHa({ restAlarmTest }) });
  await user.click(sendTest()!);
  expect(within(alarmSection()).getByText(words.testNotRun)).toBeInTheDocument();
  await pick(user, screen.getByRole('combobox', { name: copy.settings.sound }), 'Bell');
  expect(within(alarmSection()).queryByText(words.testNotRun)).toBeNull();
});

test('NONE stays pickable while a list failed, so a stored choice can be cleared', async () => {
  const options = vi.fn((kind: string) =>
    kind === 'presence' ? Promise.reject(refusal(503, 'ha_unreachable')) : Promise.resolve({ options: [], fetched_at_ms: 1 }),
  );
  const { user, written } = await openHa({ ha: fakeHa({ options }) });
  await user.click(picker(words.presenceSensor));
  expect(screen.getByText(words.cantReach)).toBeInTheDocument();
  await user.click(screen.getByRole('option', { name: words.none }));
  expect(picker(words.presenceSensor)).toHaveTextContent(words.none);
  await user.click(saveButton());
  expect(written()[0]![0]!.data).toMatchObject({ presence_sensor: null });
});

const tryAgain = () => within(section()).queryByRole('button', { name: words.retryLabel });

test.each<[string, Partial<HaStatusReply>]>([
  ['unreachable', { status: 'unreachable' }],
  ['the env login unreachable', { status: 'logged_out', from_env: true, env_error: 'ha_unreachable' }],
  ['the env login refused by Home Assistant', { status: 'logged_out', from_env: true, env_error: 'ha_refused' }],
  ['the env login not saved', { status: 'logged_out', from_env: true, env_error: 'save_failed' }],
])('%s: TRY AGAIN is offered', async (_, over) => {
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(status(over)) }) });
  expect(tryAgain()).toBeEnabled();
  expect(tryAgain()).toHaveTextContent(words.tryAgain);
});

test.each<[string, Partial<HaStatusReply>]>([
  ['connected', {}],
  ['connecting', { status: 'connecting' }],
  ['logged out', { status: 'logged_out', url: null, username: null }],
  ['the env login asks for a code', { status: 'logged_out', from_env: true, env_error: 'two_factor' }],
  ['the env URL unusable', { status: 'logged_out', from_env: true, env_error: 'bad_url' }],
  ['the env login wrong', { status: 'logged_out', from_env: true, env_error: 'wrong_login' }],
  ['the env user not allowed', { status: 'logged_out', from_env: true, env_error: 'user_not_allowed' }],
  ['the certificate untrusted', { status: 'logged_out', from_env: true, env_error: 'tls_untrusted' }],
])('%s: no TRY AGAIN', async (_, over) => {
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(status(over)) }) });
  expect(tryAgain()).toBeNull();
});

test('TRY AGAIN: busy while the server tries, then the status read again', async () => {
  let reply = status({ status: 'logged_out', from_env: true, env_error: 'ha_unreachable' });
  let answer: (value: { result: 'tried' }) => void = () => {};
  const retry = vi.fn(() => new Promise<{ result: 'tried' }>((resolve) => (answer = resolve)));
  const statusRead = vi.fn(() => Promise.resolve(reply));
  const { user } = await openHa({ ha: fakeHa({ status: statusRead, retry }) });
  const reads = statusRead.mock.calls.length;
  // By keyboard, as any button.
  tryAgain()!.focus();
  await user.keyboard('{Enter}');
  expect(retry).toHaveBeenCalledTimes(1);
  const busy = within(section()).getByRole('button', { name: words.trying });
  expect(busy).toHaveAttribute('aria-busy', 'true');
  expect(busy).toHaveAttribute('aria-disabled', 'true');
  expect(busy).toHaveFocus();
  await user.click(busy);
  expect(retry).toHaveBeenCalledTimes(1);
  reply = status({ status: 'connecting', from_env: true });
  await act(async () => answer({ result: 'tried' }));
  expect(statusRead.mock.calls.length).toBe(reads + 1);
  expect(within(section()).getByText(words.statuses.connecting)).toBeInTheDocument();
  expect(tryAgain()).toBeNull();
  expect(within(section()).queryByRole('alert')).toBeNull();
});

test('a TRY AGAIN that found Home Assistant still away says when it tried; the next tap clears it', async () => {
  let answer: (value: { result: 'tried' }) => void = () => {};
  const retry = vi.fn(() => new Promise<{ result: 'tried' }>((resolve) => (answer = resolve)));
  const { user } = await openHa({ ha: fakeHa({ status: () => Promise.resolve(status({ status: 'unreachable' })), retry }) });
  await user.click(tryAgain()!);
  await act(async () => answer({ result: 'tried' }));
  // 07:30, the tests' now.
  expect(within(section()).getByRole('status')).toHaveTextContent(words.stillOff('07:30'));
  await user.click(tryAgain()!);
  expect(within(section()).queryByText(words.stillOff('07:30'))).toBeNull();
});

test('the "tried again" line goes once the status moves on, and does not come back with it', async () => {
  let reply = status({ status: 'unreachable' });
  const { user } = await openHa({ ha: fakeHa({ status: () => Promise.resolve(reply) }) });
  await user.click(tryAgain()!);
  expect(await within(section()).findByText(words.stillOff('07:30'))).toBeInTheDocument();
  // Connected, then away again (the changes channel): the old line is not shown again.
  reply = status();
  await liveStatus('connected');
  expect(tryAgain()).toBeNull();
  await liveStatus('unreachable');
  expect(tryAgain()).toBeEnabled();
  expect(within(section()).queryByText(words.stillOff('07:30'))).toBeNull();
});

test('the connection task trying on its own (connecting, then unreachable) keeps the "tried again" line', async () => {
  const { user } = await openHa({ ha: fakeHa({ status: () => Promise.resolve(status({ status: 'unreachable' })) }) });
  await user.click(tryAgain()!);
  expect(await within(section()).findByText(words.stillOff('07:30'))).toBeInTheDocument();
  await liveStatus('connecting');
  await liveStatus('unreachable');
  expect(within(section()).getByText(words.stillOff('07:30'))).toBeInTheDocument();
});

test('a status read that failed: only its RETRY, no TRY AGAIN', async () => {
  let reads = 0;
  const ha = fakeHa({
    status: () => (++reads === 1 ? Promise.resolve(status({ status: 'unreachable' })) : Promise.reject(refusal(0, 'offline'))),
  });
  const { user } = await openHa({ ha });
  expect(tryAgain()).toBeEnabled();
  await user.click(tryAgain()!);
  expect(within(section()).getByRole('button', { name: copy.banner.retry })).toBeInTheDocument();
  expect(tryAgain()).toBeNull();
});

test('TRY AGAIN with no answer from the server says so and stays', async () => {
  const reply = status({ status: 'unreachable' });
  const ha = fakeHa({
    status: () => Promise.resolve(reply),
    retry: vi.fn(() => Promise.reject(refusal(0, 'offline'))),
  });
  const { user } = await openHa({ ha });
  await user.click(tryAgain()!);
  expect(within(section()).getByText(copy.login.offline)).toBeInTheDocument();
  expect(tryAgain()).toBeEnabled();
});
