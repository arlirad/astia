const COMMENT = /\/\*[\s\S]*?\*\/|\/\/[^\n]*/g;
const ATTRIBUTE = /\[\[[\s\S]*?\]\]/g;
const ENUM = /\benum\b([^{};]*)\{/g;
const DECLARED_NAME = /^\s*(?:(?:class|struct)\s+)?([A-Za-z_][A-Za-z0-9_]*)/;
const ENUMERATOR = /^([A-Za-z_][A-Za-z0-9_]*)\s*(?:=\s*([\s\S]+))?$/;
const DECIMAL = /^\d+$/;
const SYSCALL_NAME = /\bSYS_[A-Z0-9_]+\b/;
const SYS_PREFIX = /^SYS_([A-Z0-9_]+)$/;

const fail = (source, message) => {
  throw new Error(`${source}: ${message}`);
};

const enumBodies = (text, source) => {
  const visible = text.replace(COMMENT, '');
  const bodies = [];
  for (const match of visible.matchAll(ENUM)) {
    const closing = visible.indexOf('}', match.index + match[0].length);
    if (closing === -1) {
      fail(source, 'unterminated enumeration');
    }
    const declared = DECLARED_NAME.exec(match[1]);
    bodies.push({
      name: declared ? declared[1] : null,
      body: visible.slice(match.index + match[0].length, closing),
    });
  }
  return bodies;
};

export const parseEnumerators = (body, source) =>
  body
    .replace(ATTRIBUTE, '')
    .split(',')
    .map((raw) => raw.trim())
    .filter((chunk) => chunk.length > 0)
    .map((chunk) => {
      const match = ENUMERATOR.exec(chunk);
      if (!match) {
        fail(source, `cannot parse enumerator ${JSON.stringify(chunk)}`);
      }
      const name = match[1];
      if (match[2] === undefined) {
        return { name, value: null };
      }
      const literal = match[2].trim();
      if (!DECIMAL.test(literal)) {
        fail(source, `enumerator ${name} value ${JSON.stringify(literal)} is not a decimal integer`);
      }
      return { name, value: Number(literal) };
    });

export const parseSyscallTable = (text, source) => {
  const bodies = enumBodies(text, source).filter((entry) => SYSCALL_NAME.test(entry.body));
  if (bodies.length !== 1) {
    fail(source, `expected exactly one syscall enumeration, found ${bodies.length}`);
  }
  return parseEnumerators(bodies[0].body, source).map(({ name, value }) => {
    const match = SYS_PREFIX.exec(name);
    if (!match) {
      fail(source, `syscall enumeration entry ${JSON.stringify(name)} is not SYS_*`);
    }
    if (value === null) {
      fail(source, `syscall entry ${name} has no explicit id`);
    }
    return { id: value, name: match[1].toLowerCase() };
  });
};
