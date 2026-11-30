import { DOC_PAGES } from '../content';
import { CANONICAL_SYSCALL_IDS } from './docs.manifest';
import { DocsMarkdownRenderer } from './docs-markdown';
import { docGroupLabel, type DocPage } from './docs.model';
import {
  DEFAULT_DOCS_REPOSITORY_CONFIG,
  GitHubDocsSource,
} from './docs.repository';

const SECTION7 = {
  aio: ['docs-aio-7', ['docs-7-aio', 'docs-async-audit'], 'docs/7/aio.md'],
  alarm: ['docs-alarm-7', ['docs-7-alarm'], 'docs/7/alarm.md'],
  exec: ['docs-exec-7', ['docs-7-exec'], 'docs/7/exec.md'],
  rcu: ['docs-rcu-7', ['docs-7-rcu'], 'docs/7/rcu.md'],
  sigtimedwait: ['docs-sigtimedwait-7', ['docs-7-sigtimedwait'], 'docs/7/sigtimedwait.md'],
  spawnve: ['docs-spawnve-7', ['docs-7-spawnve'], 'docs/7/spawnve.md'],
  task: ['docs-task-7', ['docs-7-task'], 'docs/7/task.md'],
  acpi: ['docs-acpi-7', ['docs-7-acpi', 'docs-acpi'], 'docs/7/acpi.md'],
  architecture: [
    'docs-architecture-7',
    ['docs-7-architecture', 'docs-architecture-boundaries', 'docs-architecture-includes'],
    'docs/7/architecture.md',
  ],
  limits: ['docs-limits-7', ['docs-7-limits', 'docs-constant-audit'], 'docs/7/limits.md'],
  ext4: ['docs-ext4-7', ['docs-7-ext4', 'docs-ext4-kmod-design'], 'docs/7/ext4.md'],
  initrd: ['docs-initrd-7', ['docs-7-initrd', 'docs-initrd-format'], 'docs/7/initrd.md'],
  module: [
    'docs-module-7',
    ['docs-7-module', 'docs-module-abi', 'docs-module-abi-inventory'],
    'docs/7/module.md',
  ],
  net: ['docs-net-7', ['docs-7-net', 'docs-net-subsystem'], 'docs/7/net.md'],
  pci: ['docs-pci-7', ['docs-7-pci', 'docs-pci-mmio'], 'docs/7/pci.md'],
  semaphore: ['docs-semaphore-7', ['docs-7-semaphore', 'docs-semaphore'], 'docs/7/semaphore.md'],
  signals: ['docs-signals-7', ['docs-7-signals', 'docs-signals'], 'docs/7/signals.md'],
  strings: ['docs-strings-7', ['docs-7-strings', 'docs-strings'], 'docs/7/strings.md'],
  syscall: [
    'docs-syscall-7',
    ['docs-7-syscall', 'docs-syscall-handler-prototype'],
    'docs/7/syscall.md',
  ],
  tty: ['docs-tty-7', ['docs-7-tty', 'docs-tty-tiocsti', 'docs-virtual-ttv0'], 'docs/7/tty.md'],
  versioning: [
    'docs-versioning-7',
    ['docs-7-versioning', 'docs-versioning'],
    'docs/7/versioning.md',
  ],
} as const;

const SOURCE = new GitHubDocsSource(DEFAULT_DOCS_REPOSITORY_CONFIG);
const MARKDOWN = new DocsMarkdownRenderer(SOURCE);

const markdownPage = (): DocPage => ({
  slug: 'authored-io-setup',
  title: 'io_setup(2)',
  group: 'Syscall (2)',
  summary: 'Create an asynchronous I/O ring.',
  sourcePath: 'docs/2/fs/io_setup.md',
  contentKind: 'markdown',
});

const syscallPage = (): DocPage => ({
  slug: 'syscall-0-io-setup',
  title: 'io_setup(2)',
  group: 'Syscall (2)',
  summary: 'Create an asynchronous I/O ring.',
  sourcePath: 'docs/2/fs/io_setup.md',
  contentKind: 'markdown',
  implementationPath: 'kernel/src/fs/syscalls/io_setup.cpp',
  synopsisKind: 'public',
  synopsis: 'long astia_io_setup(uint32_t entries, uint32_t flags, astia_rings** out);',
});

const fetchResponse = (body: string, status = 200): Response => new Response(body, { status });
const fetchMock = (
  handler: (input: RequestInfo | URL) => Promise<Response>,
): typeof fetch => handler as typeof fetch;

describe('Authored documentation sources', () => {
  it('keeps twenty-one technical overview pages on stable slugs with aliases', () => {
    const overviews = DOC_PAGES.filter((page) => page.group === 'Manual page');
    expect(overviews.length).toBe(21);
    for (const page of overviews) {
      const expected = SECTION7[page.slug.replace('docs-', '').replace('-7', '') as keyof typeof SECTION7];
      expect(expected).withContext(page.slug).toBeDefined();
      expect(page.slug).toBe(expected[0]);
      expect(page.aliases).toEqual(expected[1]);
      expect(page.sourcePath).toBe(expected[2]);
      expect(page.title).toBe(`${page.slug.replace('docs-', '').replace('-7', '')}(7)`);
      expect(docGroupLabel(page.group)).toBe('Design (7)');
      expect(page.contentKind).toBe('markdown');
    }
  });

  it('keeps operational design notes and the aarch64 drift outside section 7', () => {
    expect(DOC_PAGES.some((page) => page.slug === 'docs-aarch64-virt-boot')).toBeFalse();
    expect(DOC_PAGES.some((page) => page.sourcePath === 'docs/aarch64-virt-boot.md')).toBeFalse();
    expect(DOC_PAGES.filter((page) => page.group === 'Manual page').length).toBe(21);
    expect(
      DOC_PAGES.filter((page) => page.group === 'Design note').map((page) => page.sourcePath).sort(),
    ).toEqual([
      'docs/ctest.md',
      'docs/openssh-port.md',
      'docs/sanitizer-ci.md',
      'docs/zsh-vga.md',
    ]);

    const syscalls = DOC_PAGES.filter((page) => page.group === 'Syscall (2)');
    expect(syscalls.length).toBe(CANONICAL_SYSCALL_IDS.length);
    for (const page of syscalls) {
      const name = page.title.replace(/\(2\)$/, '');
      const folder = page.subsystem === 'proc' ? `proc/${page.category}/` : `${page.subsystem}/`;
      expect(page.sourcePath).toBe(`docs/2/${folder}${name}.md`);
      expect(page.contentKind).toBe('markdown');
      expect(page.implementationPath).toBeTruthy();
      expect(page.subsystem).toBeTruthy();
      expect(page.category).toBeTruthy();
    }
    expect(
      syscalls.filter((page) => page.subsystem === 'dl').map((page) => page.slug),
    ).toEqual(['syscall-71-dlmap', 'syscall-72-dlunmap']);
    expect(
      syscalls.filter((page) => page.subsystem === 'mod').map((page) => page.slug),
    ).toEqual([
      'syscall-73-modopen',
      'syscall-74-modls',
      'syscall-75-modstat',
      'syscall-76-modclose',
    ]);

    for (const page of DOC_PAGES) {
      expect('content' in page).toBeFalse();
      expect((page as unknown as { content?: string }).content).toBeUndefined();
      expect(page.summary).not.toContain('\n');
    }
  });

  it('resolves both docs/2 and docs/7 authoritative paths through GitHub', async () => {
    const calls: string[] = [];
    const source = new GitHubDocsSource(
      DEFAULT_DOCS_REPOSITORY_CONFIG,
      fetchMock((input) => {
        calls.push(String(input));
        return Promise.resolve(fetchResponse('# Page\n\nBody'));
      }),
    );

    await source.load(markdownPage());
    const aio = DOC_PAGES.find((page) => page.slug === 'docs-aio-7')!;
    await source.load(aio);

    expect(calls[0]).toBe(
      'https://raw.githubusercontent.com/arlirad/astia/main/docs/2/fs/io_setup.md',
    );
    expect(calls[1]).toBe(
      'https://raw.githubusercontent.com/arlirad/astia/main/docs/7/aio.md',
    );
    expect(source.sourceUrl(aio)).toBe(
      'https://github.com/arlirad/astia/blob/main/docs/7/aio.md',
    );
  });

  it('loads authored syscall Markdown and links the implementation source', async () => {
    const body = [
      '# io_setup(2)',
      '',
      '## DESCRIPTION',
      '',
      'Create an asynchronous I/O ring.',
      '',
      '## RETURN VALUE',
      '',
      'Returns zero.',
      '',
      '## ERRORS',
      '',
      '- `-EINVAL`: Invalid arguments.',
    ].join('\n');
    const source = new GitHubDocsSource(
      DEFAULT_DOCS_REPOSITORY_CONFIG,
      fetchMock(() => Promise.resolve(fetchResponse(body))),
    );

    const markdown = await source.load(syscallPage());
    expect(markdown).toBe(body);
    expect(markdown).toContain('## DESCRIPTION');
    expect(markdown).not.toContain('## REPOSITORY SOURCE');
    expect(source.sourceUrl(syscallPage())).toBe(
      'https://github.com/arlirad/astia/blob/main/kernel/src/fs/syscalls/io_setup.cpp',
    );
  });

  it('resolves relative links and anchors from docs/7 through the nested docs/2 tree', () => {
    const markdown = [
      '[syscall](../2/fs/io_setup.md#synopsis)',
      '',
      '[external](https://example.com)',
      '',
      '[unsafe](javascript:alert(1))',
      '',
      '## OPERATION REGISTRY',
    ].join('\n');
    const html = MARKDOWN.render(markdown, 'docs/7/aio.md');

    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/docs/2/fs/io_setup.md#synopsis"',
    );
    expect(html).toContain('href="https://example.com"');
    expect(html).toContain('id="doc-operation-registry"');
    expect(html).not.toContain('javascript:');
    expect(html).toContain('unsafe');
  });

  it('resolves relative links and anchors from nested docs/2 source paths', () => {
    const markdown = [
      '[overview](../../../7/aio.md#operation-registry)',
      '',
      '[sibling](../process/uname.md)',
      '',
      '## SYNOPSIS REGISTRY',
    ].join('\n');
    const html = MARKDOWN.render(markdown, 'docs/2/proc/core/getpid.md');

    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/docs/7/aio.md#operation-registry"',
    );
    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/docs/2/proc/process/uname.md"',
    );
    expect(html).toContain('id="doc-synopsis-registry"');
  });
});
