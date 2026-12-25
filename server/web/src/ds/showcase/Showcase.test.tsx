import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { Showcase, type ShowcaseModules } from './Showcase';

const modules: ShowcaseModules = {
  '../components/SbCard/SbCard.examples.tsx': {
    layer: 'shells',
    examples: [{ name: 'titled', render: () => <p>card example</p> }],
  },
  '../components/SbSurface/SbSurface.examples.tsx': {
    layer: 'primitives',
    internal: true,
    examples: [{ name: 'plain', render: () => <p>surface example</p> }],
  },
};

test('groups the components by layer, lowest first', () => {
  render(<Showcase modules={modules} />);
  expect(screen.getAllByRole('heading', { level: 2 }).map((h) => h.textContent)).toEqual(['primitives', 'shells']);
  expect(screen.getAllByRole('heading', { level: 3 }).map((h) => h.textContent)).toEqual([
    'SbSurface (internal)',
    'SbCard',
  ]);
  expect(screen.getByText('surface example')).toBeInTheDocument();
  expect(screen.getByText('card example')).toBeInTheDocument();
});

test('switches the theme', async () => {
  render(<Showcase modules={modules} />);
  await userEvent.click(screen.getByRole('radio', { name: 'light' }));
  expect(document.documentElement.dataset.theme).toBe('light');
  await userEvent.click(screen.getByRole('radio', { name: 'dark' }));
  expect(document.documentElement.dataset.theme).toBe('dark');
});

test('renders with the components that exist', () => {
  render(<Showcase />);
  expect(screen.getByRole('radio', { name: 'system' })).toBeChecked();
});
