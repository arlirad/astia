import { TestBed } from '@angular/core/testing';
import { DOC_PAGES } from '../content';
import { DocsBrowser } from './docs-browser';
import { DocsMarkdownRenderer } from './docs-markdown';
import type { DocPage, DocsLoadStatus } from './docs.model';
import {
  DEFAULT_DOCS_REPOSITORY_CONFIG,
  GitHubDocsSource,
} from './docs.repository';
import {
  buildDocTree,
  countDocTreePages,
  docTreeAncestorKeys,
  filterDocTree,
  pageMatches,
} from './docs-tree';

const COMMAND_NAMES = [
  'basename',
  'cat',
  'chmod',
  'cp',
  'cut',
  'daemonctl',
  'dirname',
  'echo',
  'env',
  'false',
  'find',
  'grep',
  'head',
  'id',
  'ln',
  'login',
  'ls',
  'mkdir',
  'mv',
  'poweroff',
  'ps',
  'pwd',
  'readlink',
  'reboot',
  'rm',
  'sort',
  'tee',
  'touch',
  'true',
  'uname',
  'whoami',
  'wc',
] as const;

const COMMANDS = DOC_PAGES.filter((page) => page.group === 'Command (1)');
const CAT = DOC_PAGES.find((page) => page.slug === 'docs-cat-1') as DocPage;
const SOURCE = new GitHubDocsSource(DEFAULT_DOCS_REPOSITORY_CONFIG);
const MARKDOWN = new DocsMarkdownRenderer(SOURCE);

const row = (element: HTMLElement, key: string): HTMLElement | null =>
  element.querySelector<HTMLElement>(`[data-tree-key="${key}"]`);

describe('Section 1 command documentation', () => {
  beforeEach(async () => {
    await TestBed.configureTestingModule({
      imports: [DocsBrowser],
    }).compileComponents();
  });

  function render(
    slug: string | null,
    status: DocsLoadStatus,
    errorMessage: string | null = null,
  ): {
    fixture: ReturnType<typeof TestBed.createComponent<DocsBrowser>>;
    element: HTMLElement;
  } {
    const fixture = TestBed.createComponent(DocsBrowser);
    fixture.componentRef.setInput('pages', DOC_PAGES);
    fixture.componentRef.setInput('selectedSlug', slug);
    fixture.componentRef.setInput('renderedContent', '<h2 id="doc-name">NAME</h2>');
    fixture.componentRef.setInput('status', status);
    fixture.componentRef.setInput('errorMessage', errorMessage);
    fixture.componentRef.setInput('sourceUrl', slug ? SOURCE.sourceUrl(CAT) : null);
    fixture.detectChanges();
    return { fixture, element: fixture.nativeElement as HTMLElement };
  }

  it('exposes exactly the 32 canonical command pages without an aggregate', () => {
    expect(COMMANDS.length).toBe(32);
    expect(COMMANDS.map((page) => page.title.replace(/\(1\)$/, ''))).toEqual([
      ...COMMAND_NAMES,
    ]);

    for (const page of COMMANDS) {
      const name = page.title.replace(/\(1\)$/, '');
      expect(page.slug).toBe(`docs-${name}-1`);
      expect(page.aliases).toEqual([`docs-1-${name}`]);
      expect(page.title).toBe(`${name}(1)`);
      expect(page.sourcePath).toBe(`docs/1/${name}.md`);
      expect(page.implementationPath).toBe(`utils/coreutils/src/${name}.c`);
      expect(page.contentKind).toBe('markdown');
      expect(page.summary).not.toContain('\n');
      expect('content' in page).toBeFalse();
      expect((page as unknown as { content?: string }).content).toBeUndefined();
    }

    expect(
      DOC_PAGES.some(
        (page) =>
          page.slug === 'docs-coreutils-1' ||
          page.slug === 'docs-1-coreutils' ||
          page.sourcePath === 'docs/1/coreutils.md' ||
          page.aliases?.includes('docs-1-coreutils') === true,
      ),
    ).toBeFalse();
  });

  it('orders and filters the command group between guide and design groups', () => {
    const tree = buildDocTree(DOC_PAGES);

    expect(tree.map((node) => node.label)).toEqual([
      'Syscalls (2)',
      'Guide',
      'Commands (1)',
      'Design (7)',
      'Design note',
    ]);

    const commands = tree.find((node) => node.key === 'group:Command (1)');
    expect(commands).toBeDefined();
    expect(countDocTreePages(commands!)).toBe(32);
    if (commands?.kind === 'group') {
      expect(commands.children.map((node) => node.label)).toEqual(
        COMMAND_NAMES.map((name) => `${name}(1)`),
      );
    }

    const filtered = filterDocTree(tree, (page) => pageMatches(page, 'commands'));
    expect(filtered.map((node) => node.label)).toEqual(['Commands (1)']);
    expect(countDocTreePages(filtered[0])).toBe(32);
    expect(pageMatches(CAT, 'cat')).toBeTrue();
    expect(pageMatches(CAT, 'commands')).toBeTrue();
    expect(docTreeAncestorKeys(CAT)).toEqual(['group:Command (1)']);
  });

  it('resolves source links and relative Markdown links from docs/1', () => {
    expect(SOURCE.rawUrl(CAT.sourcePath)).toBe(
      'https://raw.githubusercontent.com/arlirad/astia/main/docs/1/cat.md',
    );
    expect(SOURCE.sourceUrl(CAT)).toBe(
      'https://github.com/arlirad/astia/blob/main/utils/coreutils/src/cat.c',
    );

    const html = MARKDOWN.render(
      [
        '# cat(1)',
        '',
        '[sibling](readlink.md)',
        '',
        '[module page](modclose.md)',
        '',
        '[source](../../utils/coreutils/src/cat.c)',
        '',
        '[jump](#exit-status)',
        '',
        '## EXIT STATUS',
        '',
        '- `0`: Success.',
      ].join('\n'),
      'docs/1/cat.md',
    );

    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/docs/1/readlink.md"',
    );
    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/docs/1/modclose.md"',
    );
    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/utils/coreutils/src/cat.c"',
    );
    expect(html).toContain('href="#doc-exit-status"');
    expect(html).toContain('id="doc-exit-status"');
  });

  it('reveals the command group and supports command pager navigation', () => {
    const { fixture, element } = render('docs-cat-1', 'ready');
    const selected: string[] = [];
    fixture.componentInstance.pageSelected.subscribe((slug) => selected.push(slug));

    expect(element.querySelector('.docs-page-title')?.textContent).toContain('cat(1)');
    expect(row(element, 'group:Command (1)')?.getAttribute('aria-expanded')).toBe('true');
    expect(row(element, 'page:docs-cat-1')?.getAttribute('aria-selected')).toBe('true');
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toContain(
      'utils/coreutils/src/cat.c',
    );

    element.querySelector<HTMLButtonElement>('.docs-pager-link.is-next')?.click();
    expect(selected).toEqual(['docs-chmod-1']);
  });

  it('shows loading, not-found, and retry states for a command page', () => {
    const { fixture, element } = render('docs-cat-1', 'loading');
    expect(element.querySelector('[role="status"]')?.textContent).toContain('Loading');
    expect(element.querySelector('.doc-markdown')).toBeNull();

    fixture.componentRef.setInput('status', 'not-found');
    fixture.detectChanges();
    expect(element.querySelector('[role="alert"]')?.textContent).toContain(
      'not available',
    );

    fixture.componentRef.setInput('status', 'error');
    fixture.componentRef.setInput('errorMessage', 'HTTP 503');
    fixture.detectChanges();
    expect(element.querySelector('[role="alert"]')?.textContent).toContain('HTTP 503');

    let retried = false;
    fixture.componentInstance.retryRequested.subscribe(() => (retried = true));
    element.querySelector<HTMLButtonElement>('.docs-state button')?.click();
    expect(retried).toBeTrue();
  });
});
