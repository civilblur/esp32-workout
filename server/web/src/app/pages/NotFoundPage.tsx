import { SbPage } from '../../ds';
import { copy } from '../copy';

export function NotFoundPage() {
  return <SbPage title={copy.notFound}>{null}</SbPage>;
}
