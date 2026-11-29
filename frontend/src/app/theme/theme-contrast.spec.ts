import { contrastRatio } from './wcag';
import { readThemePalettes, type ThemePalette } from './theme-tokens';

const AA_NORMAL_TEXT = 4.5;
const SURFACES = ['--bg', '--surface-0', '--surface-2', '--surface-3'] as const;

describe('Shipped theme contrast', () => {
  function palettes(): readonly ThemePalette[] {
    const found = readThemePalettes();
    expect(found.length)
      .withContext('no design-token palette was found in the loaded stylesheets')
      .toBeGreaterThan(0);
    return found;
  }

  it('reads the dark palette the app ships', () => {
    expect(palettes().map((palette) => palette.name)).toContain(':root');
  });

  it('keeps --muted helper text at WCAG AA on every surface in every theme', () => {
    for (const palette of palettes()) {
      for (const surface of SURFACES) {
        const ratio = contrastRatio(palette.tokens['--muted'], palette.tokens[surface]);
        expect(ratio)
          .withContext(`${palette.name}: --muted on ${surface} is ${ratio.toFixed(2)}:1`)
          .toBeGreaterThanOrEqual(AA_NORMAL_TEXT);
      }
    }
  });

  it('keeps --text body text at WCAG AA on every surface in every theme', () => {
    for (const palette of palettes()) {
      for (const surface of SURFACES) {
        const ratio = contrastRatio(palette.tokens['--text'], palette.tokens[surface]);
        expect(ratio)
          .withContext(`${palette.name}: --text on ${surface} is ${ratio.toFixed(2)}:1`)
          .toBeGreaterThanOrEqual(AA_NORMAL_TEXT);
      }
    }
  });

  it('rejects the reported pre-fix helper colour on --surface-2', () => {
    const [theme] = palettes();
    const ratio = contrastRatio('#777777', theme.tokens['--surface-2']);
    expect(ratio)
      .withContext(`#777777 on --surface-2 is ${ratio.toFixed(2)}:1`)
      .toBeLessThan(AA_NORMAL_TEXT);
  });
});
