import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('keeps a guarded switch arm result outside the guard', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const comment of ['/* comment */', '// comment\n']) {
      const tree = parser.parse(`class C {
  System.Func<int, int> Map(int n) => n switch {
    _ when Check() => ${comment} (x) => x,
    _ => x => -x
  };
  bool Check() => true;
}`)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        const arm = tree.rootNode.descendantsOfType('switch_expression_arm')[0];
        expect(arm?.descendantsOfType('when_clause')[0]?.text).toBe('when Check()');
        expect(arm?.namedChildren.at(-1)?.type).toBe('lambda_expression');
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});
