import { DEFAULT_DOCS_REPOSITORY_CONFIG, type DocsRepositoryConfig } from './docs.repository';
import { DOCS_BUILD_METADATA } from './docs.build.generated';
import { resolveDocsBuildRef, type DocsBuildRef } from './docs-build.model';

export type { DocsBuildMetadata, DocsBuildRef, DocsBuildSource } from './docs-build.model';
export { DOCS_BUILD_METADATA };
export { FALLBACK_DOCS_REF, resolveDocsBuildRef, shortDocsRef } from './docs-build.model';

export const DOCS_BUILD: DocsBuildRef = resolveDocsBuildRef(DOCS_BUILD_METADATA);

export const buildDocsRepositoryConfig = (
  build: DocsBuildRef = DOCS_BUILD,
): DocsRepositoryConfig => ({
  ...DEFAULT_DOCS_REPOSITORY_CONFIG,
  ref: build.ref,
  dirty: build.dirty,
});
