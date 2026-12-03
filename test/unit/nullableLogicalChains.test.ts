import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('preserves mixed logical precedence when the chain ends with a type test', () => {
  const source = 'var r = a is T?[] || b is U?[] && c is V?[];';
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(source)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    expect(
      tree.rootNode
        .descendantsOfType('binary_expression')
        .map((node) => ['left', 'operator', 'right'].map((field) => node.childForFieldName(field)?.text))
    ).toEqual([
      ['a is T?[]', '||', 'b is U?[] && c is V?[]'],
      ['b is U?[]', '&&', 'c is V?[]'],
    ]);
    expect(
      tree.rootNode.descendantsOfType('nullable_type').map((node) => [node.text, node.startIndex, node.endIndex])
    ).toEqual([
      ['T?', 13, 15],
      ['U?', 26, 28],
      ['V?', 39, 41],
    ]);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test.each(['ready.Foo()', 'ready == 1', 'ready ? x : y'])(
  'preserves nullable logical chains before the uncertified tail %s',
  (tail) => {
    const source = `var r = ${'a is T?[] && '.repeat(20)}${tail};`;
    const parser = new Parser().setLanguage(language);
    const tree = parser.parse(source)!;
    try {
      expect(tree.rootNode.hasError).toBe(false);
      expect(tree.rootNode.descendantsOfType('nullable_type')).toHaveLength(20);
      expect(
        tree.rootNode
          .descendantsOfType('conditional_expression')
          .map((node) =>
            ['condition', 'consequence', 'alternative'].map((field) => node.childForFieldName(field)?.text)
          )
      ).toEqual(tail.includes('?') ? [[`${'a is T?[] && '.repeat(20)}ready`, 'x', 'y']] : []);
      const binaries = tree.rootNode.descendantsOfType('binary_expression');
      expect(binaries[0]!.childForFieldName('operator')?.text).toBe('&&');
    } finally {
      tree.delete();
      parser.delete();
    }
  }
);
