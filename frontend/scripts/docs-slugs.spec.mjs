import assert from 'node:assert/strict';
import test from 'node:test';
import { SlugRegistry, slugOf } from './docs-slugs.mjs';

test('normalizes a path to its documented base slug', () => {
  assert.equal(slugOf('docs/ctest.md'), 'docs-ctest');
  assert.equal(slugOf('docs/openssh-port.md'), 'docs-openssh-port');
  assert.equal(slugOf('kernel/README.md'), 'kernel-readme');
});

test('keeps a single document slug unchanged when it has no collision', () => {
  const registry = new SlugRegistry();
  const slug = slugOf('docs/ctest.md');
  registry.claim(slug, 'docs/ctest.md', 'base document');
  registry.claim(slugOf('docs/zsh-vga.md'), 'docs/zsh-vga.md', 'base document');
  assert.equal(slug, 'docs-ctest');
});

test('rejects the same base name in different directories and names both sources', () => {
  const registry = new SlugRegistry();
  registry.claim(slugOf('docs/foo-bar.md'), 'docs/foo-bar.md', 'base document');
  assert.throws(
    () => registry.claim(slugOf('docs/foo_bar.md'), 'docs/foo_bar.md', 'base document'),
    {
      message: 'duplicate base document slug "docs-foo-bar": docs/foo-bar.md and docs/foo_bar.md',
    },
  );
});

test('rejects an explicit slug that would shadow a normalized base slug', () => {
  const registry = new SlugRegistry();
  registry.claim(slugOf('README.md'), 'README.md', 'base document');
  assert.throws(
    () => registry.claim('readme', 'docs/7/readme.md', 'overview page'),
    {
      message: 'duplicate overview page slug "readme": README.md and docs/7/readme.md',
    },
  );
});
