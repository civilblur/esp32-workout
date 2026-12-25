/** What a failed action of DEVICES or ACCOUNTS says. */
import { ApiError } from '../../../api/client';
import { copy } from '../../copy';

const messages: Record<string, string> = {
  busy: copy.login.busy,
  rate_limited: copy.login.rateLimited,
  offline: copy.banner.offline,
};

export const codeOf = (error: unknown): string => (error instanceof ApiError ? error.code : 'unknown');

export const failureText = (code: string): string => messages[code] ?? copy.settings.failed;
