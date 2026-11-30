import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const frontendRoot = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const repoRoot = resolve(frontendRoot, '..');
const docsDir = join(repoRoot, 'docs');
const generatorPath = join(repoRoot, 'tools/man/generate.py');
const syscallExportDir = join(frontendRoot, '.cache/syscall-docs');
const manOutputDir = join(frontendRoot, '.cache/man7');
const outputPath = join(frontendRoot, 'src/app/docs/docs.manifest.ts');
const authoredManifestPath = join(docsDir, 'manifest.json');
const guides = [
  'README.md',
  'kernel/README.md',
  'toolchain/README.md',
  'modules/README.md',
  'libc/README.md',
  'pkg/README.md',
];
const EXCLUDED_DOCS = new Set(['aarch64-virt-boot.md']);
const abiHeaderPath = join(repoRoot, 'kernel/include/astia/api/syscalls.h');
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
];

if (!existsSync(docsDir)) {
  console.log('Documentation sources are unavailable; keeping the existing docs manifest.');
  process.exit(0);
}

execFileSync(
  process.env.PYTHON ?? 'python3',
  [
    generatorPath,
    join(repoRoot, 'kernel/src'),
    manOutputDir,
    '--docs',
    docsDir,
    '--export-section2',
    syscallExportDir,
  ],
  { stdio: 'inherit' },
);

const normalize = (text) => text.replace(/\u2014/g, ' - ');
const fail = (message) => {
  throw new Error(message);
};
const requireValue = (condition, message) => {
  if (!condition) {
    fail(message);
  }
};

const formatIds = (ids) => (ids.length ? ids.join(', ') : 'none');

const requireUniqueIds = (label, ids) => {
  const duplicates = [...new Set(ids.filter((id, index) => ids.indexOf(id) !== index))];
  requireValue(duplicates.length === 0, `${label}: duplicate syscall IDs [${formatIds(duplicates)}]`);
};

const requireSameIds = (label, actualIds, expectedIds) => {
  const actual = new Set(actualIds);
  const expected = new Set(expectedIds);
  const missing = expectedIds.filter((id) => !actual.has(id));
  const extra = actualIds.filter((id) => !expected.has(id));
  requireValue(
    missing.length === 0 && extra.length === 0,
    `${label}: missing syscall IDs [${formatIds(missing)}], extra syscall IDs [${formatIds(extra)}]`,
  );
};

const ABI_SYSCALLS = [...readFileSync(abiHeaderPath, 'utf8').matchAll(/^\s*SYS_([A-Z0-9_]+)\s*=\s*(\d+)\s*,/gm)]
  .map((match) => ({ id: Number(match[2]), name: match[1].toLowerCase() }))
  .sort((left, right) => left.id - right.id);
const CANONICAL_SYSCALL_IDS = ABI_SYSCALLS.map(({ id }) => id);
const SYSCALL_NAMES_BY_ID = new Map(ABI_SYSCALLS.map(({ id, name }) => [id, name]));
const DL_SYSCALL_IDS = ABI_SYSCALLS.filter(({ name }) => name.startsWith('dl')).map(({ id }) => id);
const MOD_SYSCALL_IDS = ABI_SYSCALLS.filter(({ name }) => name.startsWith('mod')).map(({ id }) => id);
const AUTHORED_SYSCALL_IDS = CANONICAL_SYSCALL_IDS.filter(
  (id) => !DL_SYSCALL_IDS.includes(id) && !MOD_SYSCALL_IDS.includes(id),
);
requireUniqueIds('ABI syscall table', CANONICAL_SYSCALL_IDS);
requireSameIds(
  'ABI syscall table',
  CANONICAL_SYSCALL_IDS,
  Array.from({ length: CANONICAL_SYSCALL_IDS.length }, (_, index) => index),
);
requireValue(
  new Set(SYSCALL_NAMES_BY_ID.values()).size === CANONICAL_SYSCALL_IDS.length,
  'ABI syscall names must be unique',
);

const guideTitles = {
  'README.md': 'Project README',
  'kernel/README.md': 'Kernel README',
};

const plain = (text) =>
  text
    .replace(/<!--[\s\S]*?-->/g, ' ')
    .replace(/<\/?(?:p|img|br|div|span|a|table|thead|tbody|tr|td|th|ul|ol|li|h[1-6]|blockquote|pre|code|hr|strong|em|sub|sup)\b[^>]*>/gi, ' ')
    .replace(/```[\s\S]*?```/g, ' ')
    .replace(/`([^`]*)`/g, '$1')
    .replace(/\[([^\]]+)\]\([^)]+\)/g, '$1')
    .replace(/(^|\s)>\s?/g, '$1')
    .replace(/[|*#]/g, ' ')
    .replace(/\s+/g, ' ')
    .trim();

const titleOf = (content, path) => {
  const heading = content.match(/^#\s+(.+)$/m);
  return heading ? plain(heading[1]) : path;
};

const summaryOf = (content) => {
  const body = content
    .replace(/^#\s+.+$/m, '')
    .replace(/^#{1,6}\s+.+$/gm, ' ')
    .replace(/^\|.*$/gm, ' ')
    .replace(/^```[\s\S]*?```$/gm, ' ');
  const text = plain(body);
  return text.length > 180 ? `${text.slice(0, 177).trimEnd()}...` : text;
};

const synopsisOf = (content) => {
  const match = content.match(
    /## SYNOPSIS\s+(?:```c\n([\s\S]*?)\n```|([^\n]+))/,
  );
  return (match?.[1] ?? match?.[2] ?? '').trim();
};

const slugOf = (path) =>
  path
    .replace(/\.md$/i, '')
    .replace(/[^a-z0-9]+/gi, '-')
    .replace(/^-+|-+$/g, '')
    .toLowerCase();

const readAuthoredManifest = () => {
  requireValue(existsSync(authoredManifestPath), `missing authored docs manifest: ${authoredManifestPath}`);
  const manifest = JSON.parse(readFileSync(authoredManifestPath, 'utf8'));
  const syscallPages = manifest?.section2?.pages ?? [];
  const manifestIds = syscallPages.map((page) => page.id);
  requireUniqueIds('authored manifest', manifestIds);
  requireSameIds('authored manifest', manifestIds, CANONICAL_SYSCALL_IDS);
  for (const page of syscallPages) {
    requireValue(
      page.name === SYSCALL_NAMES_BY_ID.get(page.id),
      `${page.name}: authored manifest name differs from the ABI (expected ${SYSCALL_NAMES_BY_ID.get(page.id)})`,
    );
  }
  const dlPages = syscallPages.filter((page) => DL_SYSCALL_IDS.includes(page.id));
  const modPages = syscallPages.filter((page) => MOD_SYSCALL_IDS.includes(page.id));
  requireValue(
    dlPages.length === DL_SYSCALL_IDS.length,
    `authored manifest must contain ${DL_SYSCALL_IDS.length} dl pages, found ${dlPages.length}`,
  );
  requireValue(
    modPages.length === MOD_SYSCALL_IDS.length,
    `authored manifest must contain ${MOD_SYSCALL_IDS.length} mod pages, found ${modPages.length}`,
  );
  requireValue(
    AUTHORED_SYSCALL_IDS.length + DL_SYSCALL_IDS.length + MOD_SYSCALL_IDS.length === CANONICAL_SYSCALL_IDS.length,
    `ABI taxonomy does not partition all ${CANONICAL_SYSCALL_IDS.length} syscalls`,
  );
  for (const page of dlPages) {
    requireValue(page.subsystem === 'dl' && page.category === 'dl', `${page.name}: dl pages must declare the dl taxonomy`);
    requireValue(page.sourcePath === `docs/2/dl/${page.name}.md`, `${page.name}: dl pages must use docs/2/dl`);
  }
  for (const page of modPages) {
    requireValue(page.subsystem === 'mod' && page.category === 'mod', `${page.name}: mod pages must declare the mod taxonomy`);
    requireValue(page.sourcePath === `docs/2/mod/${page.name}.md`, `${page.name}: mod pages must use docs/2/mod`);
  }
  requireValue(manifest?.section1?.pages?.length === COMMAND_NAMES.length, 'authored manifest must contain 32 section-1 command pages');
  requireValue(
    manifest.section1.pages.map((page) => page.name).join(',') === COMMAND_NAMES.join(','),
    'authored section-1 commands must follow the canonical order',
  );
  for (const page of manifest.section1.pages) {
    requireValue(page.section === 1, `${page.name}: section-1 metadata must declare section 1`);
    requireValue(page.kind === 'command', `${page.name}: section-1 metadata must declare the command kind`);
    requireValue(page.slug === `docs-${page.name}-1`, `${page.name}: section-1 slug must be stable`);
    requireValue(page.title === `${page.name}(1)`, `${page.name}: section-1 title must be ${page.name}(1)`);
    requireValue(page.sourcePath === `docs/1/${page.name}.md`, `${page.name}: section-1 sourcePath must be docs/1`);
    requireValue(page.source === `utils/coreutils/src/${page.name}.c`, `${page.name}: section-1 implementation source is wrong`);
    requireValue(Array.isArray(page.aliases) && page.aliases.length === 1 && page.aliases[0] === `docs-1-${page.name}`, `${page.name}: section-1 alias must be docs-1-${page.name}`);
    requireValue(!('content' in page), 'authored command metadata must not embed Markdown bodies');
    requireValue(existsSync(join(repoRoot, page.sourcePath)), `missing authored command page: ${page.sourcePath}`);
    requireValue(existsSync(join(repoRoot, page.source)), `missing command source: ${page.source}`);
  }
  requireValue(manifest?.section7?.pages?.length === 21, 'authored manifest must contain 21 overview pages');
  for (const page of manifest.section7.pages) {
    requireValue(page.section === 7, `${page.name}: section-7 metadata must declare section 7`);
    requireValue(page.kind === 'overview', `${page.name}: section-7 metadata must declare the overview kind`);
    requireValue(page.title === `${page.name}(7)`, `${page.name}: section-7 title must be ${page.name}(7)`);
    requireValue(page.sourcePath === `docs/7/${page.name}.md`, `${page.name}: section-7 sourcePath must be docs/7`);
    requireValue(Array.isArray(page.aliases) && page.aliases.length > 0, `${page.name}: section-7 aliases are missing`);
    requireValue(!('content' in page), 'authored overview metadata must not embed Markdown bodies');
    requireValue(existsSync(join(repoRoot, page.sourcePath)), `missing overview page: ${page.sourcePath}`);
  }
  for (const page of manifest.section2.pages) {
    requireValue(!('content' in page), 'authored syscall metadata must not embed Markdown bodies');
    requireValue(typeof page.sourcePath === 'string' && page.sourcePath.startsWith('docs/2/'), `${page.name}: missing authored sourcePath`);
    requireValue(typeof page.subsystem === 'string' && page.subsystem.length > 0, `${page.name}: missing subsystem`);
    requireValue(typeof page.category === 'string' && page.category.length > 0, `${page.name}: missing category`);
  }
  return manifest;
};

const authoredManifest = readAuthoredManifest();
const authoredByName = new Map(authoredManifest.section2.pages.map((page) => [page.name, page]));
const authoredSection7 = new Map(authoredManifest.section7.pages.map((page) => [page.name, page]));

const entries = [
  ...guides
    .filter((path) => existsSync(join(repoRoot, path)))
    .map((path) => ({ path, group: 'Guide' })),
  ...readdirSync(docsDir)
    .filter((name) => name.endsWith('.md') && !EXCLUDED_DOCS.has(name))
    .sort()
    .map((name) => ({
      path: `docs/${name}`,
      group: 'Design note',
    })),
];

const basePages = entries.map(({ path, group }) => {
  const content = normalize(readFileSync(join(repoRoot, path), 'utf8'));
  return {
    slug: slugOf(path),
    title: guideTitles[path] ?? titleOf(content, path),
    group,
    summary: summaryOf(content),
    sourcePath: path,
    contentKind: 'markdown',
  };
});

for (const name of authoredSection7.keys()) {
  requireValue(existsSync(join(repoRoot, 'docs/7', `${name}.md`)), `missing docs/7/${name}.md`);
}

const overviewPages = [...authoredSection7.values()].map((page) => {
  const content = normalize(readFileSync(join(repoRoot, page.sourcePath), 'utf8'));
  const result = {
    slug: page.slug,
    title: page.title,
    group: 'Manual page',
    summary: summaryOf(content),
    sourcePath: page.sourcePath,
    contentKind: 'markdown',
  };
  if (page.aliases?.length) {
    result.aliases = page.aliases;
  }
  return result;
});

const commandPages = authoredManifest.section1.pages.map((page) => {
  const content = normalize(readFileSync(join(repoRoot, page.sourcePath), 'utf8'));
  return {
    slug: page.slug,
    title: page.title,
    group: 'Command (1)',
    summary: summaryOf(content),
    sourcePath: page.sourcePath,
    contentKind: 'markdown',
    implementationPath: page.source,
    aliases: page.aliases,
  };
});

const manifestPath = join(syscallExportDir, 'manifest.json');
requireValue(existsSync(manifestPath), `missing section-2 manifest: ${manifestPath}`);
const manifest = JSON.parse(readFileSync(manifestPath, 'utf8'));
requireValue(manifest.section === 2, 'section-2 export has the wrong section');
requireValue(
  manifest.count === CANONICAL_SYSCALL_IDS.length,
  `section-2 export declares ${manifest.count} pages, expected ${CANONICAL_SYSCALL_IDS.length}`,
);
requireValue(
  manifest.pages.length === CANONICAL_SYSCALL_IDS.length,
  `section-2 export contains ${manifest.pages.length} pages, expected ${CANONICAL_SYSCALL_IDS.length}`,
);

const syscallIds = manifest.pages.map((page) => page.id);
requireUniqueIds('section-2 export', syscallIds);
requireSameIds('section-2 export', syscallIds, CANONICAL_SYSCALL_IDS);
for (const page of manifest.pages) {
  requireValue(
    page.name === SYSCALL_NAMES_BY_ID.get(page.id),
    `${page.name}: section-2 export name differs from the ABI (expected ${SYSCALL_NAMES_BY_ID.get(page.id)})`,
  );
}

const seenSlugs = new Set(basePages.map((page) => page.slug));
const seenSourcePaths = new Set(basePages.map((page) => page.sourcePath));
for (const page of overviewPages) {
  requireValue(!seenSlugs.has(page.slug), `duplicate overview slug: ${page.slug}`);
  seenSlugs.add(page.slug);
  for (const alias of page.aliases ?? []) {
    requireValue(!seenSlugs.has(alias), `duplicate overview alias: ${alias}`);
    seenSlugs.add(alias);
  }
  requireValue(!seenSourcePaths.has(page.sourcePath), `duplicate overview source: ${page.sourcePath}`);
  seenSourcePaths.add(page.sourcePath);
}

for (const page of commandPages) {
  requireValue(!seenSlugs.has(page.slug), `duplicate command slug: ${page.slug}`);
  seenSlugs.add(page.slug);
  for (const alias of page.aliases ?? []) {
    requireValue(!seenSlugs.has(alias), `duplicate command alias: ${alias}`);
    seenSlugs.add(alias);
  }
  requireValue(!seenSourcePaths.has(page.sourcePath), `duplicate command source: ${page.sourcePath}`);
  seenSourcePaths.add(page.sourcePath);
}

const syscallPages = manifest.pages.map((entry) => {
  const authored = authoredByName.get(entry.name);
  requireValue(authored, `section-2 export contains unknown syscall: ${entry.name}`);
  requireValue(authored.id === entry.id, `${entry.name}: exported ID differs from the authored manifest`);
  requireValue(authored.slug === entry.slug, `${entry.name}: exported slug differs from the authored manifest`);
  requireValue(authored.source === entry.source, `${entry.name}: exported source differs from the authored manifest`);
  requireValue(authored.sourcePath === entry.source_path, `${entry.name}: exported source path differs from the authored manifest`);
  requireValue(authored.subsystem === entry.subsystem, `${entry.name}: exported subsystem differs from the authored manifest`);
  requireValue(authored.category === entry.category, `${entry.name}: exported category differs from the authored manifest`);
  requireValue(authored.synopsisKind === entry.synopsis_kind, `${entry.name}: exported synopsis kind differs from the authored manifest`);
  requireValue(authored.synopsis === entry.synopsis, `${entry.name}: exported synopsis differs from the authored manifest`);
  requireValue(!seenSlugs.has(entry.slug), `duplicate syscall slug: ${entry.slug}`);
  seenSlugs.add(entry.slug);
  const sourcePath = entry.source_path;
  requireValue(!seenSourcePaths.has(sourcePath), `duplicate syscall source: ${sourcePath}`);
  seenSourcePaths.add(sourcePath);
  requireValue(existsSync(join(repoRoot, sourcePath)), `missing authored syscall page: ${sourcePath}`);
  const content = normalize(readFileSync(join(repoRoot, sourcePath), 'utf8'));
  requireValue(synopsisOf(content) === entry.synopsis, `${entry.name}: authored Markdown synopsis differs`);
  return {
    slug: entry.slug,
    title: entry.title,
    group: 'Syscall (2)',
    summary: summaryOf(content),
    sourcePath,
    contentKind: 'markdown',
    implementationPath: entry.source,
    subsystem: entry.subsystem,
    category: entry.category,
    syscallId: entry.id,
    synopsisKind: entry.synopsis_kind,
    synopsis: normalize(entry.synopsis),
  };
});

const pages = [...basePages, ...commandPages, ...overviewPages, ...syscallPages];
const body = pages
  .map((page) => {
    const fields = [
      `slug: ${JSON.stringify(page.slug)}`,
      `title: ${JSON.stringify(page.title)}`,
      `group: ${JSON.stringify(page.group)}`,
      `summary: ${JSON.stringify(page.summary)}`,
      `sourcePath: ${JSON.stringify(page.sourcePath)}`,
      `contentKind: ${JSON.stringify(page.contentKind)}`,
    ];
    if (page.implementationPath) {
      fields.push(`implementationPath: ${JSON.stringify(page.implementationPath)}`);
    }
    if (page.aliases?.length) {
      fields.push(`aliases: ${JSON.stringify(page.aliases)}`);
    }
    if (page.subsystem) {
      fields.push(`subsystem: ${JSON.stringify(page.subsystem)}`);
    }
    if (page.category) {
      fields.push(`category: ${JSON.stringify(page.category)}`);
    }
    if (page.syscallId !== undefined) {
      fields.push(`syscallId: ${page.syscallId}`);
    }
    if (page.synopsisKind) {
      fields.push(`synopsisKind: ${JSON.stringify(page.synopsisKind)}`);
    }
    if (page.synopsis) {
      fields.push(`synopsis: ${JSON.stringify(page.synopsis)}`);
    }
    return `  {
    ${fields.join(',\n    ')},
  }`;
  })
  .join(',\n');

writeFileSync(
  outputPath,
  `import type { DocPage } from './docs.model';\n\nexport const CANONICAL_SYSCALL_IDS: readonly number[] = [${CANONICAL_SYSCALL_IDS.join(', ')}];\n\nexport const DOCS_MANIFEST: readonly DocPage[] = [\n${body}\n];\n`,
);
console.log(
  `Generated ${basePages.length} repository pages, ${commandPages.length} command pages, ${overviewPages.length} overview pages, and ${syscallPages.length} section-2 syscall pages as runtime metadata.`,
);
