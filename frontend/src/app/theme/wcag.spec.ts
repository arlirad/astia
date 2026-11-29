import { contrastRatio, parseColor, relativeLuminance } from './wcag';

describe('WCAG contrast math', () => {
  it('parses hex and rgb colour notations', () => {
    expect(parseColor('#fff')).toEqual({ r: 255, g: 255, b: 255 });
    expect(parseColor('#B3B3B3')).toEqual({ r: 179, g: 179, b: 179 });
    expect(parseColor('rgb(51, 51, 51)')).toEqual({ r: 51, g: 51, b: 51 });
    expect(parseColor('rgb(51 51 51 / 50%)')).toEqual({ r: 51, g: 51, b: 51 });
  });

  it('rejects values it cannot interpret', () => {
    expect(() => parseColor('var(--muted)')).toThrow();
    expect(() => parseColor('rgb(300, 0, 0)')).toThrow();
  });

  it('matches the WCAG luminance bounds', () => {
    expect(relativeLuminance(parseColor('#000'))).toBe(0);
    expect(relativeLuminance(parseColor('#fff'))).toBeCloseTo(1, 5);
  });

  it('scores the canonical black-on-white ratio as 21:1', () => {
    expect(contrastRatio('#000', '#fff')).toBeCloseTo(21, 5);
    expect(contrastRatio('#fff', '#000')).toBeCloseTo(21, 5);
  });

  it('scores the reported helper colour on --surface-2 below AA', () => {
    expect(contrastRatio('#777', '#333')).toBeCloseTo(2.82, 2);
  });
});
