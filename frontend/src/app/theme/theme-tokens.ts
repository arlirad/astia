export interface ThemePalette {
  readonly name: string;
  readonly tokens: Readonly<Record<string, string>>;
}

const REQUIRED_TOKENS = [
  '--bg',
  '--surface-0',
  '--surface-2',
  '--surface-3',
  '--text',
  '--muted',
] as const;

function readTokens(rule: CSSStyleRule): Record<string, string> {
  const tokens: Record<string, string> = {};
  for (let index = 0; index < rule.style.length; index += 1) {
    const property = rule.style.item(index);
    if (property.startsWith('--')) {
      tokens[property] = rule.style.getPropertyValue(property).trim();
    }
  }
  return tokens;
}

function isPalette(tokens: Record<string, string>): boolean {
  return REQUIRED_TOKENS.every((token) => token in tokens);
}

function collectPalettes(rules: CSSRuleList, scope: string, palettes: ThemePalette[]): void {
  for (const rule of Array.from(rules)) {
    if (rule instanceof CSSStyleRule) {
      const tokens = readTokens(rule);
      if (isPalette(tokens)) {
        palettes.push({
          name: scope ? `${scope} ${rule.selectorText}` : rule.selectorText,
          tokens,
        });
      }
    } else if (rule instanceof CSSMediaRule || rule instanceof CSSSupportsRule) {
      const nestedScope = scope ? `${scope} ${rule.conditionText}` : rule.conditionText;
      collectPalettes(rule.cssRules, nestedScope, palettes);
    }
  }
}

export function readThemePalettes(doc: Document = document): ThemePalette[] {
  const palettes: ThemePalette[] = [];
  for (const sheet of Array.from(doc.styleSheets)) {
    let rules: CSSRuleList;
    try {
      rules = sheet.cssRules;
    } catch {
      continue;
    }
    collectPalettes(rules, '', palettes);
  }
  return palettes;
}
