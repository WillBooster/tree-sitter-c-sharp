import path from 'node:path';

import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

const root = path.join(import.meta.dirname, '../..');
let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load(path.join(root, 'tree-sitter-c_sharp.wasm'));
});

test('parses the kept branch of conditional method signatures with their shared body', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const body of ['{ return value; }', '=> value;']) {
      for (const [condition, attribute] of [
        ['A', true],
        ['!A', false],
      ] as const) {
        const tree = parser.parse(`class C {
#if OUTER
#if ${condition}
[System.Obsolete] public T M<T>(T value) where T : class
#elif B
public T M<T>(T value) where T : class
#else
public T M<T>(T value) where T : class
#endif
${body}
#endif
void After() {}
}`)!;
        try {
          expect(tree.rootNode.hasError).toBe(false);
          const methods = tree.rootNode.descendantsOfType('method_declaration');
          expect(methods.map((method) => method.childForFieldName('name')?.text)).toEqual(['M', 'After']);
          expect(methods[0]!.descendantsOfType('attribute_list')).toHaveLength(attribute ? 1 : 0);
          expect(methods[0]!.childForFieldName('body')?.text).toBe(body.replace(/;$/, ''));
          expect(tree.rootNode.descendantsOfType('preproc_inactive').map((node) => node.text.split('\n')[0])).toEqual(
            attribute ? ['#elif B'] : [`#if ${condition}`, '#else']
          );
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});
