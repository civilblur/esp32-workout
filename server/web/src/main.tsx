import { StrictMode, type ReactNode } from 'react';
import { createRoot } from 'react-dom/client';
import '@fontsource-variable/saira';
import './ds/tokens/theme.css';
import { AppRoot } from './app/AppRoot';
import { SbProvider } from './ds';
import { openLocalStore } from './model/localStore';
import { registerServiceWorker } from './pwa/register';

const container = document.getElementById('root');
if (!container) throw new Error('index.html has no #root');
const root = createRoot(container);
const render = (node: ReactNode) => root.render(<StrictMode>{node}</StrictMode>);

// The showcase brings its own provider, for its theme switch. The dynamic import keeps it out of a build.
if (import.meta.env.DEV && location.pathname === '/__showcase') {
  void import('./ds/showcase/Showcase').then(({ Showcase }) => render(<Showcase />));
} else {
  // Once, before the app: the replica starts from it. It never rejects.
  void openLocalStore().then((store) =>
    render(
      <SbProvider>
        <AppRoot store={store} />
      </SbProvider>,
    ),
  );
}

registerServiceWorker();
