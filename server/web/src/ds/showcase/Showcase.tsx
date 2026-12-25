// Development only, at /__showcase: every component's examples, grouped by layer, in either theme. It shows names
// from the code and has no words of its own.
import { useState } from 'react';
import { SB_LAYERS } from '../foundation/layers';
import { SbProvider, type SbProviderProps } from '../foundation/SbProvider';
import type { SbComponentLayer, SbExample } from '../foundation/types';

export interface ShowcaseModule {
  layer: SbComponentLayer;
  examples: SbExample[];
  /** A building block the barrel does not export. */
  internal?: boolean;
}

/** Examples modules by path. */
export type ShowcaseModules = Record<string, ShowcaseModule>;

const componentModules = import.meta.glob<ShowcaseModule>('../components/*/*.examples.tsx', { eager: true });

const THEMES = ['system', 'dark', 'light'] as const satisfies readonly NonNullable<SbProviderProps['theme']>[];

const componentName = (path: string) => path.slice(path.lastIndexOf('/') + 1).replace('.examples.tsx', '');

export function Showcase({ modules = componentModules }: { modules?: ShowcaseModules }) {
  const [theme, setTheme] = useState<(typeof THEMES)[number]>('system');
  const components = Object.entries(modules)
    .map(([path, module]) => ({ ...module, name: componentName(path) }))
    .sort((a, b) => a.name.localeCompare(b.name));

  return (
    <SbProvider theme={theme}>
      <main className="@container/sb-shell flex flex-col gap-sb-lg p-sb-lg">
        <fieldset className="flex gap-sb-md">
          <legend className="text-sb-label-xs text-sb-description">theme</legend>
          {THEMES.map((value) => (
            <label key={value} className="flex min-h-11 items-center gap-sb-xs text-sb-label-sm">
              <input type="radio" name="theme" checked={theme === value} onChange={() => setTheme(value)} />
              {value}
            </label>
          ))}
        </fieldset>
        {SB_LAYERS.map((layer) => {
          const members = components.filter((component) => component.layer === layer);
          if (members.length === 0) return null;
          return (
            <section key={layer} className="flex flex-col gap-sb-md">
              <h2 className="text-sb-headline-xl">{layer}</h2>
              {members.map(({ name, internal, examples }) => (
                <article key={name} className="flex flex-col gap-sb-sm">
                  <h3 className="text-sb-title-lg">{internal ? `${name} (internal)` : name}</h3>
                  {examples.map((example) => (
                    <div key={example.name} className="border border-sb-outline p-sb-md">
                      <p className="pb-sb-xs text-sb-label-xs text-sb-description">{example.name}</p>
                      {example.render()}
                    </div>
                  ))}
                </article>
              ))}
            </section>
          );
        })}
      </main>
    </SbProvider>
  );
}
