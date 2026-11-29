export const escapeHtml = (value: string): string =>
  value.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

export const escapeAttribute = (value: string): string =>
  escapeHtml(value).replace(/"/g, '&quot;');

export const slugify = (value: string): string =>
  value
    .replace(/<[^>]+>/g, '')
    .replace(/&[^;]+;/g, '')
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, '-')
    .replace(/^-+|-+$/g, '') || 'section';

export const HEADING_ID_PREFIX = 'doc-';

export class HeadingIds {
  private readonly used = new Set<string>();

  next(text: string): string {
    const base = `${HEADING_ID_PREFIX}${slugify(text)}`;
    let id = base;
    for (let suffix = 1; this.used.has(id); suffix += 1) {
      id = `${base}-${suffix}`;
    }
    this.used.add(id);
    return id;
  }
}
