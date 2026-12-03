import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('preserves a following switch section after a parenthesized repeated type-test guard', () => {
  const parser = new Parser().setLanguage(language);
  const following = 'case var w when (e?[0] is T is U): break;';
  const source = `switch (y) { case var v when (flag ? a?[0] is T is U : false): break; ${following} }`;
  const tree = parser.parse(source)!;
  try {
    expect(tree.rootNode.hasError, source).toBe(false);
    const section = tree.rootNode.descendantsOfType('switch_section').find((node) => node.text === following);
    expect(section?.hasError, source).toBe(false);
    expect(
      section?.descendantsOfType('when_clause').map((node) => node.text),
      source
    ).toEqual(['when (e?[0] is T is U)']);
    expect(
      section?.descendantsOfType('conditional_access_expression').map((node) => node.text),
      source
    ).toEqual(['e?[0]']);
  } finally {
    tree.delete();
    parser.delete();
  }
});
