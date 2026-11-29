import {
  DOCS_BUILD,
  DOCS_BUILD_METADATA,
  FALLBACK_DOCS_REF,
  buildDocsRepositoryConfig,
  resolveDocsBuildRef,
} from './docs-build';
import { shortDocsRef } from './docs-build.model';
import type { DocPage } from './docs.model';
import { DEFAULT_DOCS_REPOSITORY_CONFIG, GitHubDocsSource } from './docs.repository';

const SHA = '0123456789abcdef0123456789abcdef01234567';
const METADATA = { sha: SHA, dirty: false, source: 'git' as const, version: '1.0.0' };

const page: DocPage = {
  slug: 'readme',
  title: 'Project README',
  group: 'Guide',
  summary: 'Build and run.',
  sourcePath: 'README.md',
  contentKind: 'markdown',
};

describe('Documentation build revision', () => {
  it('keeps main as the explicit local-development default', () => {
    expect(DEFAULT_DOCS_REPOSITORY_CONFIG.ref).toBe(FALLBACK_DOCS_REF);
    expect(DEFAULT_DOCS_REPOSITORY_CONFIG.dirty).toBeFalse();
  });

  it('links every generated URL to the built commit', () => {
    const build = resolveDocsBuildRef(METADATA);
    const config = buildDocsRepositoryConfig(build);
    const source = new GitHubDocsSource(config);

    expect(build).toEqual({ ref: SHA, dirty: false, source: 'git' });
    expect(config.ref).toBe(SHA);
    expect(source.rawUrl(page.sourcePath)).toBe(
      `https://raw.githubusercontent.com/arlirad/astia/${SHA}/README.md`,
    );
    expect(source.sourceUrl(page)).toBe(`https://github.com/arlirad/astia/blob/${SHA}/README.md`);
    expect(source.sourceUrl({ ...page, implementationPath: 'kernel/src/kernel.cpp' })).toBe(
      `https://github.com/arlirad/astia/blob/${SHA}/kernel/src/kernel.cpp`,
    );
    expect(source.resolveLink('docs/ctest.md', 'README.md')).toBe(
      `https://github.com/arlirad/astia/blob/${SHA}/docs/ctest.md`,
    );
    expect(source.resolveLink('kernel', 'README.md')).toBe(
      `https://github.com/arlirad/astia/tree/${SHA}/kernel`,
    );
    expect(source.resolveImage('img/banner.png', 'README.md')).toBe(
      `https://raw.githubusercontent.com/arlirad/astia/${SHA}/img/banner.png`,
    );
  });

  it('keeps a dirty build on the last commit and marks the ref dirty', () => {
    const build = resolveDocsBuildRef({ ...METADATA, dirty: true });
    const config = buildDocsRepositoryConfig(build);
    const source = new GitHubDocsSource(config);

    expect(build).toEqual({ ref: SHA, dirty: true, source: 'git' });
    expect(config.ref).toBe(SHA);
    expect(config.dirty).toBeTrue();
    expect(source.sourceUrl(page)).toContain(`/blob/${SHA}/`);
    expect(source.sourceUrl(page)).not.toContain('/main/');
  });

  it('falls back to main when no Git revision is available', () => {
    for (const metadata of [
      { sha: '', dirty: false, source: 'fallback' as const, version: '' },
      { sha: 'not-a-sha', dirty: true, source: 'git' as const, version: '' },
    ]) {
      const build = resolveDocsBuildRef(metadata);
      const source = new GitHubDocsSource(buildDocsRepositoryConfig(build));

      expect(build).toEqual({ ref: FALLBACK_DOCS_REF, dirty: false, source: 'fallback' });
      expect(source.rawUrl(page.sourcePath)).toBe(
        `https://raw.githubusercontent.com/arlirad/astia/${FALLBACK_DOCS_REF}/README.md`,
      );
    }
  });

  it('reflects the metadata generated for this build', () => {
    if (DOCS_BUILD_METADATA.source === 'git') {
      expect(DOCS_BUILD_METADATA.sha).toMatch(/^[0-9a-f]{40}$/);
      expect(DOCS_BUILD).toEqual({
        ref: DOCS_BUILD_METADATA.sha,
        dirty: DOCS_BUILD_METADATA.dirty,
        source: 'git',
      });
      expect(shortDocsRef(DOCS_BUILD.ref)).toBe(DOCS_BUILD_METADATA.sha.slice(0, 12));
      return;
    }

    expect(DOCS_BUILD).toEqual({ ref: FALLBACK_DOCS_REF, dirty: false, source: 'fallback' });
  });
});
