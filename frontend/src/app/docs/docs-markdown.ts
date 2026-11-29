import { InjectionToken, inject } from '@angular/core';
import { Marked, type RendererObject } from 'marked';
import { DOCS_SOURCE, type DocsLinkResolver } from './docs.repository';
import { escapeAttribute, escapeHtml, slugify } from './docs-utils';

const CENTERED_IMAGE_BLOCK =
  /^\s*<p[ \t]+align="center"[ \t]*>\s*<img[ \t]+([^<>]*?)\s*\/?>\s*<\/p>\s*$/i;
const IMAGE_ATTRIBUTE = /([a-z][a-z-]*)[ \t]*=[ \t]*"([^"]*)"/gi;
const CENTERED_IMAGE_ATTRIBUTES = new Set(['src', 'alt', 'width']);
const CENTERED_IMAGE_WIDTH = /^\d+(?:px)?$/i;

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

export class DocsMarkdownRenderer {
  constructor(private readonly resolver: DocsLinkResolver) {}

  render(markdown: string, sourcePath: string): string {
    const resolver = this.resolver;
    const renderer: RendererObject = {
      heading({ tokens, depth }) {
        const html = this.parser.parseInline(tokens);
        return `<h${depth} id="doc-${slugify(html)}">${html}</h${depth}>\n`;
      },
      link({ href, title, tokens }) {
        const html = this.parser.parseInline(tokens);
        const resolved = href.startsWith('#')
          ? `#doc-${slugify(href.slice(1))}`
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

    const marked = new Marked({ gfm: true });
    marked.use({ renderer });
    return marked.parse(markdown.replace(/^#\s+.+\n+/, ''), { async: false });
  }
}

export const DOCS_MARKDOWN_RENDERER = new InjectionToken<DocsMarkdownRenderer>(
  'DOCS_MARKDOWN_RENDERER',
  {
    providedIn: 'root',
    factory: () => new DocsMarkdownRenderer(inject(DOCS_SOURCE)),
  },
);
