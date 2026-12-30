/**
 * The server's own Home Assistant login and what goes through it (`protocol/README.md` "Home Assistant login",
 * "Home Assistant options and actions"). The password is sent once, in the body, and kept nowhere here.
 */
import { createApiRequest, type ApiClientOptions } from './client';
import type {
  HaAction,
  HaLoginReply,
  HaOptionKind,
  HaOptionsReply,
  HaRestAlarmStop,
  HaRestAlarmTest,
  HaRetryReply,
  HaStatusReply,
} from './types';

export interface HaApi {
  status(): Promise<HaStatusReply>;
  login(url: string, username: string, password: string): Promise<HaLoginReply>;
  sendCode(code: string): Promise<HaLoginReply>;
  logout(): Promise<void>;
  /** TRY AGAIN: the server tries to reach Home Assistant now; answers once that attempt ended (up to 15 s). */
  retry(): Promise<HaRetryReply>;
  /** `refresh`: the server fetches the list again (unless it did less than 5 s ago). */
  options(kind: HaOptionKind, refresh?: boolean): Promise<HaOptionsReply>;
  act(action: HaAction): Promise<void>;
  /** SEND TEST of the Speaker rest alarm: the sound on every Alarm speaker now (at most one per 3 s). */
  restAlarmTest(test: HaRestAlarmTest): Promise<void>;
  /** STOP TEST: media_stop on those speakers now. */
  restAlarmTestStop(stop: HaRestAlarmStop): Promise<void>;
}

export function createHaApi(options: ApiClientOptions = {}): HaApi {
  const { request } = createApiRequest(options);
  return {
    status: () => request('GET', '/ha'),
    login: (url, username, password) => request('POST', '/ha/login', { url, username, password }),
    sendCode: (code) => request('POST', '/ha/login/code', { code }),
    logout: () => request('DELETE', '/ha/session'),
    retry: () => request('POST', '/ha/retry'),
    options: (kind, refresh = false) =>
      request('GET', `/ha/options?${new URLSearchParams({ kind, ...(refresh && { refresh: '1' }) }).toString()}`),
    act: (action) => request('POST', '/ha/actions', action),
    restAlarmTest: (test) => request('POST', '/ha/rest-alarm-test', test),
    restAlarmTestStop: (stop) => request('POST', '/ha/rest-alarm-test/stop', stop),
  };
}

/** Where no client is given (page tests that don't look at HOME ASSISTANT): nothing ever answers. */
export const silentHaApi: HaApi = {
  status: () => new Promise(() => {}),
  login: () => new Promise(() => {}),
  sendCode: () => new Promise(() => {}),
  logout: () => new Promise(() => {}),
  retry: () => new Promise(() => {}),
  options: () => new Promise(() => {}),
  act: () => new Promise(() => {}),
  restAlarmTest: () => new Promise(() => {}),
  restAlarmTestStop: () => new Promise(() => {}),
};
