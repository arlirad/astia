import type { ResolveFn } from '@angular/router';
import { DOC_PAGES } from '../content';
import type { DocPage } from './docs.model';

export const DOCS_INDEX_TITLE = 'Documentation: Astia';

const pagesBySlug: ReadonlyMap<string, DocPage> = new Map(
  DOC_PAGES.flatMap((page) => [
    [page.slug, page] as const,
    ...(page.aliases ?? []).map((alias) => [alias, page] as const),
  ]),
);

export const docPageBySlug = (slug: string | null | undefined): DocPage | null =>
  slug ? (pagesBySlug.get(slug) ?? null) : null;

export const docPageTitle = (page: DocPage | null): string => {
  const title = page?.title.trim();
  return title ? `${title} - ${DOCS_INDEX_TITLE}` : DOCS_INDEX_TITLE;
};

export const documentationTitle: ResolveFn<string> = (route) =>
  docPageTitle(docPageBySlug(route.paramMap.get('slug')));
