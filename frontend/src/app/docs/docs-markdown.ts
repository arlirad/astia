import { InjectionToken, inject } from '@angular/core';
import { Marked, type RendererObject, type Token, type Tokens } from 'marked';
import { DOCS_SOURCE, type DocsLinkResolver } from './docs.repository';
import { HEADING_ID_PREFIX, HeadingIds, escapeAttribute, escapeHtml, slugify } from './docs-utils';

const CENTERED_IMAGE_BLOCK =
  /^\s*<p[ \t]+align="center"[ \t]*>\s*<img[ \t]+([^<>]*?)\s*\/?>\s*<\/p>\s*$/i;
const IMAGE_ATTRIBUTE = /([a-z][a-z-]*)[ \t]*=[ \t]*"([^"]*)"/gi;
const CENTERED_IMAGE_ATTRIBUTES = new Set(['src', 'alt', 'width']);
const CENTERED_IMAGE_WIDTH = /^\d+(?:px)?$/i;

const DOCUMENT_TITLE = /^#\s+[^\r\n]+(?:\r?\n+|$)/;

// The page title renders as the only <h1>, so authored headings are normalised
// under it: the shallowest heading in the body becomes <h2>, deeper headings keep
// their relative order, and nothing renders above <h2> or below <h6>.
const TOP_SECTION_LEVEL = 2;
const MAX_HEADING_LEVEL = 6;

interface CenteredImage {
  readonly src: string;
  readonly alt: string | null;
  readonly width: string | null;
}

const parseAttributes = (source: string): Map<string, string> | null => {
  const attributes = new Map<string, string>();
  let cursor = 0;
  for (const match of source.matchAll(IMAGE_ATTRIBUTE)) {
    if (source.slice(cursor, match.index).trim() !== '') {
      return null;
    }
    const name = match[1].toLowerCase();
    if (attributes.has(name) || !CENTERED_IMAGE_ATTRIBUTES.has(name)) {
      return null;
    }
    attributes.set(name, match[2]);
    cursor = match.index + match[0].length;
  }
  return source.slice(cursor).trim() === '' ? attributes : null;
};

const parseCenteredImage = (text: string): CenteredImage | null => {
  const block = CENTERED_IMAGE_BLOCK.exec(text.trim());
  if (!block) {
    return null;
  }
  const attributes = parseAttributes(block[1]);
  const src = attributes?.get('src');
  if (!attributes || !src) {
    return null;
  }
  const width = attributes.get('width') ?? null;
  if (width !== null && !CENTERED_IMAGE_WIDTH.test(width)) {
    return null;
  }
  return { src, alt: attributes.get('alt') ?? null, width };
};

const renderCenteredImage = (
  text: string,
  sourcePath: string,
  resolver: DocsLinkResolver,
): string => {
  const image = parseCenteredImage(text);
  const resolved = image ? resolver.resolveImage(image.src, sourcePath) : null;
  if (!image || !resolved) {
    return '';
  }
  const alt = image.alt ?? '';
  const width = image.width ? ` width="${escapeAttribute(image.width)}"` : '';
  return `<p align="center"><img src="${escapeAttribute(resolved)}" alt="${escapeAttribute(alt)}"${width}></p>`;
};

const headingDepths = (tokens: readonly Token[]): number[] =>
  tokens.flatMap((token) => {
    if (token.type === 'heading') {
      return [token.depth];
    }
    const nested = (token as Tokens.Generic).tokens ?? [];
    const items = token.type === 'list' ? (token as Tokens.List).items : [];
    return [
      ...headingDepths(nested),
      ...items.flatMap((item: Tokens.ListItem) => headingDepths(item.tokens)),
    ];
  });

const sectionOffset = (tokens: readonly Token[]): number => {
  const depths = headingDepths(tokens);
  return depths.length ? TOP_SECTION_LEVEL - Math.min(...depths) : 0;
};

const headingLevel = (depth: number, offset: number): number =>
  Math.min(MAX_HEADING_LEVEL, Math.max(TOP_SECTION_LEVEL, depth + offset));

export class DocsMarkdownRenderer {
  constructor(private readonly resolver: DocsLinkResolver) {}

  render(markdown: string, sourcePath: string): string {
    const resolver = this.resolver;
    const marked = new Marked({ gfm: true });
    const tokens = marked.lexer(markdown.replace(DOCUMENT_TITLE, ''));
    const offset = sectionOffset(tokens);
    const headingIds = new HeadingIds();
    const renderer: RendererObject = {
      heading({ tokens: headingTokens, depth }) {
        const level = headingLevel(depth, offset);
        const html = this.parser.parseInline(headingTokens);
        return `<h${level} id="${headingIds.next(html)}">${html}</h${level}>\n`;
      },
      link({ href, title, tokens }) {
        const html = this.parser.parseInline(tokens);
        const resolved = href.startsWith('#')
          ? `#${HEADING_ID_PREFIX}${slugify(href.slice(1))}`
          : resolver.resolveLink(href, sourcePath);
        if (!resolved) {
          return html;
        }
        const titleAttribute = title ? ` title="${escapeAttribute(title)}"` : '';
        return `<a href="${escapeAttribute(resolved)}"${titleAttribute}>${html}</a>`;
      },
      image({ href, title, text }) {
        const resolved = resolver.resolveImage(href, sourcePath);
        if (!resolved) {
          return escapeHtml(text);
        }
        const titleAttribute = title ? ` title="${escapeAttribute(title)}"` : '';
        return `<img src="${escapeAttribute(resolved)}" alt="${escapeAttribute(text)}"${titleAttribute}>`;
      },
      html({ text }) {
        return renderCenteredImage(text, sourcePath, resolver);
      },
    };

    marked.use({ renderer });
    return marked.parser(tokens);
  }
}

export const DOCS_MARKDOWN_RENDERER = new InjectionToken<DocsMarkdownRenderer>(
  'DOCS_MARKDOWN_RENDERER',
  {
    providedIn: 'root',
    factory: () => new DocsMarkdownRenderer(inject(DOCS_SOURCE)),
  },
);
