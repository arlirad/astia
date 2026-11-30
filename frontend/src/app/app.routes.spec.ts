import { TestBed } from '@angular/core/testing';
import { Router, provideRouter } from '@angular/router';
import { RouterTestingHarness } from '@angular/router/testing';
import { routes } from './app.routes';
import { DocumentationPage } from './documentation/documentation-page';
import { DOCS_FETCH } from './docs/docs.repository';
import { DOC_SYSCALLS_KEY } from './docs/docs-tree';
import { HomePage } from './home/home';

async function settle(harness: RouterTestingHarness): Promise<void> {
  harness.detectChanges();
  await harness.fixture.whenStable();
  await Promise.resolve();
  await new Promise((resolve) => setTimeout(resolve, 0));
  harness.detectChanges();
}

describe('Application routes', () => {
  beforeEach(async () => {
    const fetchSpy = jasmine.createSpy('fetch').and.callFake((input: RequestInfo | URL) => {
      const url = String(input);
      if (url.endsWith('/docs/7/aio.md')) {
        return Promise.resolve(
          new Response('# aio(7)\n\n## DESCRIPTION\n\nRuntime content.', {
            status: 200,
          }),
        );
      }
      if (url.endsWith('/docs/1/cat.md')) {
        return Promise.resolve(
          new Response(
            '# cat(1)\n\n## NAME\n\ncat - concatenate files\n\n## DESCRIPTION\n\nCopy files to standard output.\n\n## EXIT STATUS\n\n- `0`: Success.',
            { status: 200 },
          ),
        );
      }
      if (url.endsWith('/docs/2/fs/io_setup.md')) {
        return Promise.resolve(
          new Response(
            '# io_setup(2)\n\n## DESCRIPTION\n\nCreate an asynchronous I/O ring.\n\n## RETURN VALUE\n\nReturns zero.\n\n## ERRORS\n\n- `-EINVAL`: Invalid arguments.',
            { status: 200 },
          ),
        );
      }
      if (url.endsWith('/docs/2/proc/process/uname.md')) {
        return Promise.resolve(
          new Response(
            '# uname(2)\n\n## DESCRIPTION\n\nRead the system identity.\n\n## RETURN VALUE\n\nReturns zero.\n\n## ERRORS\n\n- `-EFAULT`: Invalid output.',
            { status: 200 },
          ),
        );
      }
      if (url.endsWith('/docs/2/dl/dlmap.md')) {
        return Promise.resolve(
          new Response(
            '# dlmap(2)\n\n## DESCRIPTION\n\nMap a shared-library image.\n\n## RETURN VALUE\n\nReturns the load bias.\n\n## ERRORS\n\n- `-EINVAL`: Invalid flags.',
            { status: 200 },
          ),
        );
      }
      return Promise.resolve(
        new Response('long astia_io_setup(uint32_t entries, uint32_t flags, astia_rings** out) {\n  return 0;\n}', {
          status: 200,
        }),
      );
    });

    await TestBed.configureTestingModule({
      providers: [provideRouter(routes), { provide: DOCS_FETCH, useValue: fetchSpy }],
    }).compileComponents();
  });

  it('renders the homepage at / without the docs browser', async () => {
    const harness = await RouterTestingHarness.create();
    const component = await harness.navigateByUrl('/', HomePage);
    const element = harness.routeNativeElement as HTMLElement;

    expect(component).toBeInstanceOf(HomePage);
    expect(element.querySelector('h1')?.textContent).toContain(
      'An operating system built to be understood.',
    );
    expect(element.querySelector('app-docs-browser')).toBeNull();
  });

  it('sets document.title from the selected documentation page', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-aio-7', DocumentationPage);

    expect(document.title).toBe('aio(7) - Documentation: Astia');
  });

  it('updates document.title when another documentation page is selected', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-aio-7', DocumentationPage);
    await harness.navigateByUrl('/documentation/docs-cat-1', DocumentationPage);

    expect(document.title).toBe('cat(1) - Documentation: Astia');
  });

  it('restores the documentation index title when navigating back to the index', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-aio-7', DocumentationPage);
    await harness.navigateByUrl('/documentation', DocumentationPage);

    expect(document.title).toBe('Documentation: Astia');
  });

  it('restores the site title when leaving documentation', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-aio-7', DocumentationPage);
    await harness.navigateByUrl('/', HomePage);

    expect(document.title).toBe('Astia: a freestanding x86_64 operating system');
  });

  it('renders the documentation index at /documentation', async () => {
    const harness = await RouterTestingHarness.create();
    const component = await harness.navigateByUrl('/documentation', DocumentationPage);
    const element = harness.routeNativeElement as HTMLElement;

    expect(component).toBeInstanceOf(DocumentationPage);
    expect(element.querySelectorAll('[role="treeitem"][aria-level="1"]').length).toBe(5);
    expect(element.querySelectorAll('.docs-index-link').length).toBe(0);
    expect(element.querySelector('[role="tree"]')?.textContent).toContain('Syscalls (2)');
    expect(element.querySelector('[role="tree"]')?.textContent).toContain('Commands (1)');
    expect(element.querySelector('[role="tree"]')?.textContent).toContain('Design (7)');
    expect(
      element
        .querySelector(`[data-tree-key="${DOC_SYSCALLS_KEY}"]`)
        ?.getAttribute('aria-expanded'),
    ).toBe('false');
    expect(element.querySelector('.docs-page-title')).toBeNull();
    expect(element.querySelector('h1.eyebrow')?.textContent).toContain('Documentation');
    expect(element.querySelectorAll('h1').length).toBe(1);
    expect(element.textContent).not.toContain('Design notes, boundaries, and current limits.');
    expect(element.textContent).not.toContain(
      'Bundled from the repository Markdown sources.',
    );

    const shell = element.querySelector('#documentation .shell');
    const sectionHead = shell?.querySelector('.section-head');
    const docsBrowser = shell?.querySelector('app-docs-browser');
    expect(sectionHead?.nextElementSibling).toBe(docsBrowser);
    expect(docsBrowser?.querySelector('.docs-index')).toBeTruthy();
    expect(docsBrowser?.querySelector('.docs-welcome')).toBeNull();
    expect(element.textContent).not.toContain('Browse the Astia documentation.');
  });

  it('renders a deep-linked documentation page', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-aio-7', DocumentationPage);
    harness.detectChanges();
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain(
      'aio(7)',
    );
    expect(element.textContent).not.toContain('\u2014');
  });

  it('gives a documentation page a single h1 with sections below it', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-aio-7', DocumentationPage);
    await settle(harness);
    const element = harness.routeNativeElement as HTMLElement;
    const headings = [...element.querySelectorAll<HTMLElement>('h1, h2, h3, h4, h5, h6')];

    expect(headings.map((heading) => heading.tagName)).toEqual(['H1', 'H2']);
    expect(headings[0].classList).toContain('docs-page-title');
    expect(headings[0].textContent).toContain('aio(7)');
    expect(headings[1].textContent).toContain('DESCRIPTION');
  });

  it('resolves the new section-7 alias to the stable route page', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-7-aio', DocumentationPage);
    harness.detectChanges();
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain(
      'aio(7)',
    );
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toContain(
      'docs/7/aio.md',
    );
  });

  it('resolves legacy design-note aliases to migrated section-7 pages', async () => {
    const harness = await RouterTestingHarness.create();
    for (const [slug, title, source] of [
      ['docs-acpi', 'acpi(7)', 'docs/7/acpi.md'],
      ['docs-pci-mmio', 'pci(7)', 'docs/7/pci.md'],
      ['docs-module-abi', 'module(7)', 'docs/7/module.md'],
      ['docs-async-audit', 'aio(7)', 'docs/7/aio.md'],
    ] as const) {
      await harness.navigateByUrl(`/documentation/${slug}`, DocumentationPage);
      harness.detectChanges();
      const element = harness.routeNativeElement as HTMLElement;
      expect(element.querySelector('.docs-page-title')?.textContent).toContain(title);
      expect(element.querySelector('.docs-source')?.getAttribute('href')).toContain(source);
    }
  });

  it('renders a command page on its stable route with a source link', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-cat-1', DocumentationPage);
    await settle(harness);
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain('cat(1)');
    expect(element.querySelector('.doc-markdown')?.textContent).toContain('NAME');
    expect(element.querySelector('.doc-markdown')?.textContent).toContain(
      'Copy files to standard output.',
    );
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toBe(
      'https://github.com/arlirad/astia/blob/main/utils/coreutils/src/cat.c',
    );
    expect(
      element
        .querySelector('[data-tree-key="group:Command (1)"]')
        ?.getAttribute('aria-expanded'),
    ).toBe('true');
    expect(
      element
        .querySelector('[data-tree-key="page:docs-cat-1"]')
        ?.getAttribute('aria-selected'),
    ).toBe('true');
  });

  it('resolves the command alias to the stable route page', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-1-cat', DocumentationPage);
    await settle(harness);
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain('cat(1)');
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toBe(
      'https://github.com/arlirad/astia/blob/main/utils/coreutils/src/cat.c',
    );
  });

  it('does not expose an aggregate coreutils route', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/docs-1-coreutils', DocumentationPage);
    await settle(harness);
    const router = TestBed.inject(Router);
    const element = harness.routeNativeElement as HTMLElement;

    expect(router.url).toBe('/documentation');
    expect(element.querySelector('.docs-page-title')).toBeNull();
    expect(element.querySelector('[role="tree"]')?.textContent).toContain('Commands (1)');
  });

  it('renders a deep-linked authored section-2 syscall page', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/syscall-0-io-setup', DocumentationPage);
    await settle(harness);
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain(
      'io_setup(2)',
    );
    expect(element.querySelector('.doc-markdown')?.textContent).toContain(
      'Create an asynchronous I/O ring.',
    );
    expect(element.querySelector('.doc-markdown')?.textContent).toContain(
      'RETURN VALUE',
    );
    expect(element.querySelector('.doc-markdown')?.textContent).not.toContain(
      'REPOSITORY SOURCE',
    );
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toContain(
      'kernel/src/fs/syscalls/io_setup.cpp',
    );
  });

  it('serves the dl taxonomy page on its stable route', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/syscall-71-dlmap', DocumentationPage);
    await settle(harness);
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain(
      'dlmap(2)',
    );
    expect(element.querySelector('.doc-markdown')?.textContent).toContain(
      'Map a shared-library image.',
    );
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toBe(
      'https://github.com/arlirad/astia/blob/main/kernel/src/dl/syscalls/dlmap.cpp',
    );
    expect(
      element
        .querySelector(`[data-tree-key="${DOC_SYSCALLS_KEY}"]`)
        ?.getAttribute('aria-expanded'),
    ).toBe('true');
    expect(
      element
        .querySelector('[data-tree-key="taxonomy:dl"]')
        ?.getAttribute('aria-expanded'),
    ).toBe('true');
    expect(
      element.querySelector('[data-tree-key="page:syscall-71-dlmap"]')
        ?.getAttribute('aria-selected'),
    ).toBe('true');
  });

  it('serves syscall-70 uname on its stable route', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation/syscall-70-uname', DocumentationPage);
    await settle(harness);
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain(
      'uname(2)',
    );
    expect(element.querySelector('.doc-markdown')?.textContent).toContain(
      'Read the system identity.',
    );
    expect(element.querySelector('.doc-markdown')?.textContent).toContain('ERRORS');
    expect(element.querySelector('.doc-markdown')?.textContent).not.toContain(
      'REPOSITORY SOURCE',
    );
    expect(element.querySelector('.docs-source')?.getAttribute('href')).toBe(
      'https://github.com/arlirad/astia/blob/main/kernel/src/proc/syscalls/process/uname.cpp',
    );
    expect(
      element
        .querySelector(`[data-tree-key="${DOC_SYSCALLS_KEY}"]`)
        ?.getAttribute('aria-expanded'),
    ).toBe('true');
    expect(
      element
        .querySelector('[data-tree-key="taxonomy:proc"]')
        ?.getAttribute('aria-expanded'),
    ).toBe('true');
    expect(
      element
        .querySelector('[data-tree-key="taxonomy:proc/process"]')
        ?.getAttribute('aria-expanded'),
    ).toBe('true');
    expect(
      element
        .querySelector('[data-tree-key="page:syscall-70-uname"]')
        ?.getAttribute('aria-selected'),
    ).toBe('true');
  });

  it('keeps the docs filter and category state across result navigation', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation', DocumentationPage);
    let element = harness.routeNativeElement as HTMLElement;
    const input = element.querySelector<HTMLInputElement>('.docs-filter input');

    if (input) {
      input.value = 'design (7)';
      input.dispatchEvent(new Event('input', { bubbles: true }));
    }
    harness.detectChanges();
    const filteredCount = element.querySelectorAll('.docs-index-link').length;

    await TestBed.inject(Router).navigateByUrl('/documentation/docs-aio-7');
    harness.detectChanges();
    element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-page-title')?.textContent).toContain(
      'aio(7)',
    );
    expect(element.querySelector<HTMLInputElement>('.docs-filter input')?.value).toBe(
      'design (7)',
    );
    expect(element.querySelectorAll('.docs-index-link').length).toBe(filteredCount);
    expect(
      element.querySelectorAll('.docs-group-toggle[aria-expanded="true"]').length,
    ).toBeGreaterThan(0);

    await TestBed.inject(Router).navigateByUrl('/documentation');
    harness.detectChanges();
    element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector<HTMLInputElement>('.docs-filter input')?.value).toBe(
      'design (7)',
    );
    expect(element.querySelectorAll('.docs-index-link').length).toBe(filteredCount);
  });

  it('keeps the taxonomy tree on the index without filter controls', async () => {
    const harness = await RouterTestingHarness.create();
    await harness.navigateByUrl('/documentation', DocumentationPage);
    const element = harness.routeNativeElement as HTMLElement;

    expect(element.querySelector('.docs-taxonomy')).toBeNull();
    expect(element.querySelectorAll('.docs-index select').length).toBe(0);
    expect(element.querySelector('[data-tree-key="taxonomy:syscalls"]')).toBeTruthy();
    expect(element.querySelector('[data-tree-key="taxonomy:proc"]')).toBeNull();

    element.querySelector<HTMLElement>('[data-tree-key="taxonomy:syscalls"]')?.click();
    harness.detectChanges();

    expect(element.querySelector('[data-tree-key="taxonomy:proc"]')).toBeTruthy();
    expect(element.querySelector('[data-tree-key="taxonomy:proc/process"]')).toBeNull();
    expect(element.querySelector('.docs-count')?.textContent).toContain('pages');
  });
});
