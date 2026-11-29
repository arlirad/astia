import { TestBed } from '@angular/core/testing';
import { Title } from '@angular/platform-browser';
import type { DocPage } from './docs.model';
import { DOCS_INDEX_TITLE, docPageBySlug, docPageTitle } from './docs-title';

const specialPage: DocPage = {
  slug: 'special',
  title: '  A & B <tag> &amp;  ',
  group: 'Guide',
  summary: 'A page with markup-like title text.',
  sourcePath: 'special.md',
  contentKind: 'markdown',
};

describe('documentation titles', () => {
  let originalTitle: string;

  beforeEach(() => {
    originalTitle = document.title;
  });

  afterEach(() => {
    document.title = originalTitle;
  });

  it('resolves pages by canonical slug and alias', () => {
    expect(docPageBySlug('docs-cat-1')?.title).toBe('cat(1)');
    expect(docPageBySlug('docs-1-cat')?.slug).toBe('docs-cat-1');
    expect(docPageBySlug('missing-page')).toBeNull();
    expect(docPageBySlug(null)).toBeNull();
  });

  it('formats page titles and trims surrounding whitespace', () => {
    expect(docPageTitle(specialPage)).toBe('A & B <tag> &amp; - Documentation: Astia');
    expect(docPageTitle(null)).toBe(DOCS_INDEX_TITLE);
    expect(docPageTitle({ ...specialPage, title: '   ' })).toBe(DOCS_INDEX_TITLE);
  });

  it('sets HTML characters in page titles as literal text', () => {
    TestBed.inject(Title).setTitle(docPageTitle(specialPage));

    expect(document.title).toBe('A & B <tag> &amp; - Documentation: Astia');
    expect(document.querySelector('title')?.textContent).toBe(
      'A & B <tag> &amp; - Documentation: Astia',
    );
    expect(document.querySelector('title')?.innerHTML).toBe(
      'A &amp; B &lt;tag&gt; &amp;amp; - Documentation: Astia',
    );
  });
});
