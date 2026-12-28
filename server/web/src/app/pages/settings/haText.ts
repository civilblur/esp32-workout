/** What HOME ASSISTANT says for the server's answers (`protocol/README.md` "Home Assistant login", its codes). */
import type { HaStatusReply } from '../../../api/types';
import { copy } from '../../copy';

const words = copy.homeAssistant;

/** Where a refused login's line goes: under URL (the address) or under PASSWORD (the login). */
export interface LoginLine {
  text: string;
  at: 'url' | 'login';
}

/** The host as typed, without scheme, login, port or path: `homeassistant.local` of `http://homeassistant.local:8123`. */
function hostOf(url: string): string {
  return url
    .trim()
    .replace(/^[a-z]+:\/\//i, '')
    .replace(/^[^@/]*@/, '')
    .replace(/[:/?#].*$/, '');
}

export function loginLine(code: string, detail: string, typedUrl: string): LoginLine {
  switch (code) {
    case 'bad_url':
      return { text: words.badUrl, at: 'url' };
    case 'ha_unreachable': {
      // Docker on the Mac often can't resolve a .local name (spec 6e): then the hint names it as typed.
      const host = hostOf(typedUrl);
      return { text: host.toLowerCase().includes('.local') ? words.cantReachLocal(host) : words.cantReach, at: 'url' };
    }
    case 'tls_untrusted':
      return { text: words.certificate, at: 'url' };
    case 'wrong_login':
      return { text: words.wrongLogin, at: 'login' };
    case 'user_not_allowed':
      return { text: words.notAllowed, at: 'login' };
    case 'ha_refused':
      return { text: detail ? words.refused(detail) : words.loginFailed, at: 'login' };
    case 'login_expired':
      return { text: words.loginExpired, at: 'login' };
    case 'save_failed':
      return { text: words.notSaved, at: 'login' };
    case 'offline':
      return { text: copy.login.offline, at: 'login' };
    default:
      // login_running, a server failure, anything new.
      return { text: words.loginFailed, at: 'login' };
  }
}

/** The code step's line for a code that may be sent again; `null`: the login is over, back to the form. */
export function codeLine(code: string): string | null {
  if (code === 'wrong_code') return words.wrongCode;
  if (code === 'ha_unreachable') return words.cantReach;
  if (code === 'offline') return copy.login.offline;
  return null;
}

type EnvReason = keyof typeof words.envReasons;

/** Why the server's env login failed, and what to do about it (`env_error`). */
export function envRefusal(code: string): { reason: string; fix: string } {
  const reason = words.envReasons[(code in words.envReasons ? code : 'other') as EnvReason];
  if (code === 'two_factor') return { reason, fix: words.envFixTwoFactor };
  if (code === 'ha_unreachable') return { reason, fix: words.envFixUrl };
  if (code === 'tls_untrusted') return { reason, fix: words.envFixCertificate };
  if (code === 'bad_url') return { reason, fix: words.envFixBadUrl };
  if (code === 'wrong_login' || code === 'user_not_allowed') return { reason, fix: words.envFixLogin };
  return { reason, fix: words.envFixRestart };
}

/**
 * The env login failures TRY AGAIN runs the env login again for: the server's own list (`RETRYABLE_ENV_ERRORS`). Any
 * other needs the server's settings changed (and a wrong login tried again only brings Home Assistant's IP ban nearer).
 */
const RETRYABLE_ENV_ERRORS = new Set(['ha_unreachable', 'ha_refused', 'save_failed']);

/**
 * Whether HOME ASSISTANT offers TRY AGAIN: unreachable, or the env login failed in a way that may pass by itself (Home
 * Assistant blocked or down, the login not saved, Home Assistant refusing for its own reason). Never while connected.
 */
export function canRetry(reply: HaStatusReply): boolean {
  if (reply.status === 'connected') return false;
  if (reply.status === 'unreachable') return true;
  return reply.env_error !== null && RETRYABLE_ENV_ERRORS.has(reply.env_error);
}

/** A picker list that couldn't be read: its line, whether it is a warning, and whether TRY AGAIN can help. */
export function listLine(code: string): { text: string; warn: boolean; retry: boolean } {
  if (code === 'ha_logged_out') return { text: words.logInFirst, warn: false, retry: false };
  if (code === 'offline') return { text: copy.login.offline, warn: true, retry: true };
  if (code === 'ha_unreachable') return { text: words.cantReach, warn: true, retry: true };
  return { text: copy.settings.failed, warn: true, retry: true };
}
