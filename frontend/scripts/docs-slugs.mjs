export const slugOf = (path) =>
  path
    .replace(/\.md$/i, '')
    .replace(/[^a-z0-9]+/gi, '-')
    .replace(/^-+|-+$/g, '')
    .toLowerCase();

export class SlugRegistry {
  #owners = new Map();

  claim(slug, sourcePath, kind = 'document') {
    const existing = this.#owners.get(slug);
    if (existing !== undefined) {
      throw new Error(`duplicate ${kind} slug "${slug}": ${existing} and ${sourcePath}`);
    }
    this.#owners.set(slug, sourcePath);
  }
}
