import assert from 'node:assert/strict';
import test from 'node:test';

import { parseSyscallTable } from './abi-syscalls.mjs';

const header = (body) => `enum {\n${body}\n};\n`;

test('parses a final enumerator without a trailing comma', () => {
  assert.deepEqual(parseSyscallTable(header('    SYS_FIRST = 0,\n    SYS_LAST = 1'), 'fixture'), [
    { id: 0, name: 'first' },
    { id: 1, name: 'last' },
  ]);
});

test('parses comments, attributes, and line breaks', () => {
  assert.deepEqual(
    parseSyscallTable(
      header(
        '    /* SYS_GHOST = 7 */\n    [[deprecated]] SYS_FIRST // trailing\n        = 0,\n    SYS_LAST = 1',
      ),
      'fixture',
    ),
    [
      { id: 0, name: 'first' },
      { id: 1, name: 'last' },
    ],
  );
});

test('rejects unparseable enumeration text', () => {
  for (const body of [
    '    SYS_FIRST = 0,\n    ???',
    '    SYS_FIRST = 0,\n    SYS_LAST = next',
    '    SYS_FIRST = 0,\n    SYS_LAST',
    '    FIRST = 0',
  ]) {
    assert.throws(() => parseSyscallTable(header(body), 'fixture'), /fixture:/, body);
  }
  assert.throws(() => parseSyscallTable('enum {\n    SYS_FIRST = 0', 'fixture'), /fixture:/);
  assert.throws(() => parseSyscallTable('', 'fixture'), /fixture:/);
});
