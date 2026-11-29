export type DocsBuildSource = 'git' | 'fallback';

export interface DocsBuildMetadata {
  readonly sha: string;
  readonly dirty: boolean;
  readonly source: DocsBuildSource;
  readonly version: string;
}

export interface DocsBuildRef {
  readonly ref: string;
  readonly dirty: boolean;
  readonly source: DocsBuildSource;
}

export const FALLBACK_DOCS_REF = 'main';

const COMMIT_SHA = /^[0-9a-f]{7,64}$/i;

export const resolveDocsBuildRef = (metadata: DocsBuildMetadata): DocsBuildRef => {
  const sha = metadata.sha.trim().toLowerCase();
  if (metadata.source === 'git' && COMMIT_SHA.test(sha)) {
    return { ref: sha, dirty: metadata.dirty, source: 'git' };
  }
  return { ref: FALLBACK_DOCS_REF, dirty: false, source: 'fallback' };
};

export const shortDocsRef = (ref: string): string =>
  COMMIT_SHA.test(ref) ? ref.slice(0, 12) : ref;
