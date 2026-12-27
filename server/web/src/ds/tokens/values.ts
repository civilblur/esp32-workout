// Generated from source.ts by `npm run tokens`. Never edit.
import type { SbSpacing, SbTextSize } from '../foundation/types';
import type { SbColorRole, SbGroupKey, SbTheme } from './source';

export const colorValues: Record<SbTheme, Record<SbColorRole, string>> = {
  "dark": {
    "surface": "#0B1016",
    "on-surface": "#F2F5F7",
    "description": "#9A9EA2",
    "outline": "#244B54",
    "accent": "#5FD4E6",
    "accent-strong": "#5FD4E6",
    "accent-container": "#15282F",
    "on-accent-container": "#5FD4E6",
    "warning": "#E6B35F",
    "disabled": "#3E4248",
    "scrim": "#0B1016CC"
  },
  "light": {
    "surface": "#FFFFFF",
    "on-surface": "#0A0A0A",
    "description": "#676767",
    "outline": "#80CEDF",
    "accent": "#009DBF",
    "accent-strong": "#00809C",
    "accent-container": "#E0F3F7",
    "on-accent-container": "#00809C",
    "warning": "#9A6417",
    "disabled": "#C9C9C9",
    "scrim": "#FFFFFFCC"
  }
};

export const groupColorValues: Record<SbTheme, Record<SbGroupKey, string>> = {
  "dark": {
    "shoulders": "#3D9BFF",
    "traps": "#73B6FD",
    "chest": "#FF6F1F",
    "back": "#FB9760",
    "core": "#A58CFF",
    "glutes": "#BCACFD",
    "forearms": "#FFBF1A",
    "calves": "#FBCF5C",
    "biceps": "#FF4D9A",
    "triceps": "#FB7FB6",
    "quads": "#26D158",
    "hamstrings": "#63DC88"
  },
  "light": {
    "shoulders": "#0066E6",
    "traps": "#034AA4",
    "chest": "#E85500",
    "back": "#A53F03",
    "core": "#5B2EE6",
    "glutes": "#4323A4",
    "forearms": "#C98500",
    "calves": "#906003",
    "biceps": "#C8006A",
    "triceps": "#8F034D",
    "quads": "#00A832",
    "hamstrings": "#037926"
  }
};

export const textValues: Record<SbTextSize, number> = {
  "xs": 12,
  "sm": 14,
  "md": 15,
  "lg": 18,
  "xl": 32,
  "2xl": 40,
  "3xl": 72
};

export const spaceValues: Record<Exclude<SbSpacing, 'none'>, number> = {
  "2xs": 4,
  "xs": 8,
  "sm": 12,
  "md": 16,
  "lg": 24,
  "xl": 32
};

export const durationValues: Record<'short' | 'medium' | 'long', number> = {
  "short": 150,
  "medium": 300,
  "long": 600
};

export const delayValues: Record<'stagger' | 'wave', number> = {
  "stagger": 40,
  "wave": 6
};

export const easingValues: Record<'enter' | 'exit' | 'move' | 'settle', [number, number, number, number]> = {
  "enter": [
    0.2,
    0,
    0,
    1
  ],
  "exit": [
    0.4,
    0,
    1,
    1
  ],
  "move": [
    0.4,
    0,
    0.2,
    1
  ],
  "settle": [
    0.33,
    1,
    0.68,
    1
  ]
};
