import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import '@fontsource-variable/saira';
import './ds/tokens/theme.css';
import { AppRoot } from './app/AppRoot';

const root = document.getElementById('root');
if (!root) throw new Error('index.html has no #root');

createRoot(root).render(
  <StrictMode>
    <AppRoot />
  </StrictMode>,
);
