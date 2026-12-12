import { Language, Parser } from '@willbooster/web-tree-sitter';
import { afterAll, beforeAll, expect, test } from 'vitest';

let language: Language;
let parser: Parser;

const wrappers = [
  { name: 'regular', open: '$"{', close: '}"' },
  { name: 'verbatim', open: '$@"{', close: '}"' },
  { name: 'raw', open: '$"""{', close: '}"""' },
  { name: 'raw with two dollars', open: '$$"""{{', close: '}}"""' },
];

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
  parser = new Parser().setLanguage(language);
});

afterAll(() => parser.delete());

test.each(wrappers)('retains nested conditional expressions in $name interpolation holes', ({ open, close }) => {
  for (const expression of ['(a ? b : c)', 'F(a ? b : c)']) {
    const source = `var r = ${open}${expression}:X${close};`;
    const tree = parser.parse(source)!;
    try {
      expect(tree.rootNode.hasError, source).toBe(false);
      const hole = tree.rootNode.descendantsOfType('interpolation')[0];
      expect(hole?.descendantsOfType('conditional_expression')[0]?.text, source).toBe('a ? b : c');
      expect(hole?.descendantsOfType('interpolation_format_clause')[0]?.text, source).toBe(':X');
    } finally {
      tree.delete();
    }
  }
});

test.each(wrappers)('retains conditional element access before $name interpolation formats', ({ open, close }) => {
  for (const expression of ['a?[0]', 'a?[0]?[1]', 'a?.b?[0]', '(a?[0])', 'F(a?[0])']) {
    for (const format of [':C', ':N0', '://', ':/*', ':=>', ':??=', ':+1', ':!', ':.x', ':&&y', ':[1]', ':is']) {
      const source = `var r = ${open}${expression}${format}${close};`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        const hole = tree.rootNode.descendantsOfType('interpolation')[0];
        expect(
          hole?.namedChildren.map((node) => node.text),
          source
        ).toContain(expression);
        expect(hole?.descendantsOfType('conditional_access_expression').length, source).toBeGreaterThan(0);
        expect(hole?.descendantsOfType('conditional_expression'), source).toHaveLength(0);
        expect(hole?.descendantsOfType('interpolation_format_clause')[0]?.text, source).toBe(format);
      } finally {
        tree.delete();
      }
    }
  }
});

test.each(wrappers)('preserves nested empty-collection ternaries in $name interpolation holes', ({ open, close }) => {
  for (const condition of ['x is T', 'x is a?.b']) {
    const expression = `(${condition} ? [] : a is U?[] ? [a] : b)`;
    for (const suffix of ['', ':C', ',10:C']) {
      const source = `var r = ${open}${expression}${suffix}${close};`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(
          tree.rootNode
            .descendantsOfType('conditional_expression')
            .map((node) => [node.childForFieldName('condition')?.text, node.childForFieldName('consequence')?.text]),
          source
        ).toEqual([
          [condition, '[]'],
          ['a is U?[]', '[a]'],
        ]);
      } finally {
        tree.delete();
      }
    }
  }
});
