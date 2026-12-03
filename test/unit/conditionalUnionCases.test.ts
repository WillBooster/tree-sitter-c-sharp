import { Language, Parser } from '@willbooster/web-tree-sitter';
import { expect, test } from 'vitest';

test('requires a type between union case separators across conditional branches', async () => {
  await Parser.init();
  const parser = new Parser().setLanguage(await Language.load('tree-sitter-c_sharp.wasm'));
  const cases = [
    { source: 'int,\n#if A\nstring,\n#else\nlong,\n#endif\nbool', valid: true },
    { source: 'int\n#if A\n, string\n#else\n, long\n#endif', valid: true },
    { source: '#if A\nint\n#else\n#if B\nstring\n#else\nlong\n#endif\n#endif', valid: true },
    { source: '#if A\n#endif', valid: false },
    { source: '#if A\nint,\n#else\nstring,\n#endif', valid: false },
    { source: 'int,\n#if A\n,,\n#else\n,string\n#endif', valid: false },
  ];
  try {
    for (const { source, valid } of cases) {
      const tree = parser.parse(`union U(\n${source}\n);`)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(!valid);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});
