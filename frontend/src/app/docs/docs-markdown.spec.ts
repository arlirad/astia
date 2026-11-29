import { DocsMarkdownRenderer } from './docs-markdown';
import {
  DEFAULT_DOCS_REPOSITORY_CONFIG,
  GitHubDocsSource,
} from './docs.repository';

const source = new GitHubDocsSource(DEFAULT_DOCS_REPOSITORY_CONFIG);
const renderer = new DocsMarkdownRenderer(source);

describe('DocsMarkdownRenderer', () => {
  it('rewrites relative links and images against the source path', () => {
    const html = renderer.render(
      [
        '# Project README',
        '',
        '[testing](docs/ctest.md)',
        '',
        '![banner](img/banner.png "Logo")',
      ].join('\n'),
      'README.md',
    );

    expect(html).not.toContain('<h1');
    expect(html).toContain(
      'href="https://github.com/arlirad/astia/blob/main/docs/ctest.md"',
    );
    expect(html).toContain(
      'src="https://raw.githubusercontent.com/arlirad/astia/main/img/banner.png"',
    );
    expect(html).toContain('alt="banner"');
    expect(html).toContain('title="Logo"');
  });

  it('keeps safe external links and rewrites heading anchors', () => {
    const html = renderer.render(
      [
        '[external](https://example.com/docs)',
        '',
        '[jump](#build-and-run)',
        '',
        '## Build and run',
      ].join('\n'),
      'README.md',
    );

    expect(html).toContain('href="https://example.com/docs"');
    expect(html).toContain('href="#doc-build-and-run"');
    expect(html).toContain('id="doc-build-and-run"');
  });

  it('drops unsafe URLs and raw HTML', () => {
    const html = renderer.render(
      [
        '[bad](javascript:alert(1))',
        '',
        '<script>alert(1)</script>',
        '',
        '<img src="x" onerror="alert(1)">',
        '',
        '## Safe',
      ].join('\n'),
      'README.md',
    );

    expect(html).not.toContain('javascript:');
    expect(html).not.toContain('<script');
    expect(html).not.toContain('onerror');
    expect(html).toContain('bad');
    expect(html).toContain('Safe');
  });

  it('renders the README banner paragraph as a resolved centered image', () => {
    const html = renderer.render(
      [
        '<!-- SPDX-License-Identifier: MIT -->',
        '',
        '<p align="center">',
        '  <img src="img/banner.png" alt="Astia banner" width="320px">',
        '</p>',
        '',
        '> A small, freestanding operating-system project.',
      ].join('\n'),
      'README.md',
    );

    expect(html).toContain(
      '<p align="center"><img src="https://raw.githubusercontent.com/arlirad/astia/main/img/banner.png" alt="Astia banner" width="320px"></p>',
    );
    expect(html).not.toContain('<!--');
    expect(html).toContain('A small, freestanding operating-system project.');
  });

  it('drops raw HTML that does not match the centered image allowlist', () => {
    const html = renderer.render(
      [
        '<script>alert(1)</script>',
        '',
        '<p align="center"><img src="x" onerror="alert(1)"></p>',
        '',
        "<p align='center'><img src='img/banner.png' alt='Astia banner'></p>",
        '',
        '<p align="left"><img src="img/banner.png" alt="Astia banner"></p>',
        '',
        '<p align="center"><img src="javascript:alert(1)" alt="Astia banner"></p>',
        '',
        '<p align="center"><img src="img/banner.png" alt="Astia banner" width="100%;background:url(x)"></p>',
        '',
        '<p align="center"><img src="img/banner.png" alt="Astia banner"></p><br>',
        '',
        '## Safe',
      ].join('\n'),
      'README.md',
    );

    expect(html).not.toContain('<script');
    expect(html).not.toContain('onerror');
    expect(html).not.toContain('javascript:');
    expect(html).not.toContain('<p align');
    expect(html).not.toContain('<img');
    expect(html).toContain('<h2 id="doc-safe">Safe</h2>');
  });

  it('leaves Markdown pages without raw HTML unchanged', () => {
    const html = renderer.render(
      [
        'Intro paragraph with **bold** and `code`.',
        '',
        '## Details',
        '',
        '- first',
        '- second',
        '',
        '```c',
        'int value;',
        '```',
      ].join('\n'),
      'docs/example.md',
    );

    expect(html).toBe(
      [
        '<p>Intro paragraph with <strong>bold</strong> and <code>code</code>.</p>',
        '<h2 id="doc-details">Details</h2>',
        '<ul>',
        '<li>first</li>',
        '<li>second</li>',
        '</ul>',
        '<pre><code class="language-c">int value;',
        '</code></pre>',
        '',
      ].join('\n'),
    );
  });

  it('renders source pages as a fenced code block', () => {
    const html = renderer.render(
      '## REPOSITORY SOURCE\n\n```cpp\nlong astia_uname(astia_utsname* output);\n```',
      'kernel/src/proc/syscalls/process/uname.cpp',
    );

    expect(html).toContain('<h2 id="doc-repository-source">REPOSITORY SOURCE</h2>');
    expect(html).toContain(
      'long astia_uname(astia_utsname* output);',
    );
  });

  it('starts authored sections at h2 under the page title and keeps nesting order', () => {
    const html = renderer.render(
      ['# exec(7)', '', '## DESCRIPTION', '', '### Loading', '', '#### Asynchronous'].join('\n'),
      'docs/7/exec.md',
    );
    const levels = [...html.matchAll(/<h(\d) /g)].map((match) => Number(match[1]));

    expect(levels).toEqual([2, 3, 4]);
    expect(html).not.toContain('<h1');
    expect(html).toContain('<h2 id="doc-description">DESCRIPTION</h2>');
    expect(html).toContain('<h3 id="doc-loading">Loading</h3>');
    expect(html).toContain('<h4 id="doc-asynchronous">Asynchronous</h4>');
  });

  it('lifts documents that start below h2 so the outline has no gap', () => {
    const html = renderer.render(
      ['### Deep', '', '#### Deeper', '', '##### Deepest'].join('\n'),
      'docs/example.md',
    );

    expect(html).not.toContain('<h1');
    expect(html).toContain('<h2 id="doc-deep">Deep</h2>');
    expect(html).toContain('<h3 id="doc-deeper">Deeper</h3>');
    expect(html).toContain('<h4 id="doc-deepest">Deepest</h4>');
  });

  it('never emits an h1 from a stray second title heading and clamps at h6', () => {
    const html = renderer.render(
      ['# Title', '', '# Stray', '', '## Section', '', '###### Deep'].join('\n'),
      'README.md',
    );

    expect(html).not.toContain('<h1');
    expect(html).toContain('<h2 id="doc-stray">Stray</h2>');
    expect(html).toContain('<h3 id="doc-section">Section</h3>');
    expect(html).toContain('<h6 id="doc-deep">Deep</h6>');
  });

  it('keeps heading anchors keyed to the text rather than the rendered level', () => {
    const html = renderer.render('### Build and run', 'README.md');

    expect(html).toContain('<h2 id="doc-build-and-run">Build and run</h2>');
  });

  it('normalises headings on both sides of an allowlisted banner block', () => {
    const html = renderer.render(
      [
        '# Project README',
        '',
        '### Before banner',
        '',
        '<p align="center">',
        '  <img src="img/banner.png" alt="Astia banner" width="320px">',
        '</p>',
        '',
        '#### After banner',
      ].join('\n'),
      'README.md',
    );
    const levels = [...html.matchAll(/<h(\d) /g)].map((match) => Number(match[1]));

    expect(levels).toEqual([2, 3]);
    expect(html).not.toContain('<h1');
    expect(html).toContain('<h2 id="doc-before-banner">Before banner</h2>');
    expect(html).toContain(
      '<p align="center"><img src="https://raw.githubusercontent.com/arlirad/astia/main/img/banner.png" alt="Astia banner" width="320px"></p>',
    );
    expect(html).toContain('<h3 id="doc-after-banner">After banner</h3>');
  });

  it('gives duplicate headings distinct ids in document order', () => {
    const html = renderer.render(
      ['## Usage', '', '## Usage', '', '## Usage'].join('\n'),
      'README.md',
    );
    const ids = [...html.matchAll(/<h2 id="([^"]+)"/g)].map((match) => match[1]);

    expect(ids).toEqual(['doc-usage', 'doc-usage-1', 'doc-usage-2']);
  });

  it('keeps an authored anchor on the duplicate it names', () => {
    const html = renderer.render(
      [
        '[first](#usage)',
        '',
        '[second](#usage-1)',
        '',
        '## Usage',
        '',
        '## Usage',
      ].join('\n'),
      'README.md',
    );

    expect(html).toContain('href="#doc-usage"');
    expect(html).toContain('href="#doc-usage-1"');
    expect(html).toContain('<h2 id="doc-usage">Usage</h2>');
    expect(html).toContain('<h2 id="doc-usage-1">Usage</h2>');
  });

  it('does not reuse a numbered heading slug for a duplicate', () => {
    const html = renderer.render(
      ['## Build and run', '', '## Build and run', '', '## Build and run 1'].join('\n'),
      'README.md',
    );
    const ids = [...html.matchAll(/<h2 id="([^"]+)"/g)].map((match) => match[1]);

    expect(ids).toEqual(['doc-build-and-run', 'doc-build-and-run-1', 'doc-build-and-run-1-1']);
    expect(new Set(ids).size).toBe(ids.length);
  });

  it('keeps duplicate heading ids stable when earlier content changes', () => {
    const idsFor = (intro: string): string[] =>
      [
        ...renderer
          .render([intro, '', '## Usage', '', '## Usage'].join('\n'), 'README.md')
          .matchAll(/<h2 id="([^"]+)"/g),
      ].map((match) => match[1]);

    expect(idsFor('First introduction.')).toEqual(['doc-usage', 'doc-usage-1']);
    expect(idsFor('A different, longer introduction.')).toEqual(['doc-usage', 'doc-usage-1']);
  });
});
