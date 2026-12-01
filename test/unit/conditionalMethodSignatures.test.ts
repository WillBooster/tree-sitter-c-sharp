import assert from 'node:assert/strict';
import path from 'node:path';

import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

const root = path.join(import.meta.dirname, '../..');
let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load(path.join(root, 'tree-sitter-c_sharp.wasm'));
});

test('preserves conditional method signatures and shared bodies', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const body of ['{ return value; }', '=> value;']) {
      const tree = parser.parse(`class C {
#if OUTER
#if A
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
        const signatures = tree.rootNode.descendantsOfType('method_signature');
        expect(signatures).toHaveLength(3);
        for (const signature of signatures) {
          expect(signature.childForFieldName('name')?.text).toBe('M');
          expect(signature.childForFieldName('returns')?.text).toBe('T');
          expect(signature.childForFieldName('type_parameters')?.text).toBe('<T>');
          expect(signature.childForFieldName('parameters')?.text).toBe('(T value)');
          expect(signature.descendantsOfType('type_parameter_constraints_clause').map((node) => node.text)).toEqual([
            'where T : class',
          ]);
        }
        const methods = tree.rootNode.descendantsOfType('method_declaration');
        expect(methods).toHaveLength(1);
        assert.ok(methods[0]);
        expect(methods[0].childForFieldName('name')?.text).toBe('After');
        const conditional = tree.rootNode.descendantsOfType('conditional_method_declaration');
        expect(conditional).toHaveLength(1);
        expect(conditional[0]?.childForFieldName('body')?.text).toBe(body.replace(/;$/, ''));
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps conditional else clauses and error-only branches in a return directive', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  int M(bool ready, bool value) {
    if (ready) return value ? 0 :
#if A
      1;
      if (value) Log();
#if TRACE
      else Warn();
#endif
#else
#error Unsupported
#endif
    return 2;
  }
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const conditional = tree.rootNode.descendantsOfType('conditional_expression')[0];
    const alternative = conditional?.childForFieldName('alternative');
    expect(alternative?.type).toBe('preproc_if');
    const nestedIf = alternative?.descendantsOfType('if_statement')[0];
    expect(nestedIf?.namedChildren.find((node) => node.type === 'preproc_if')?.text).toContain('else Warn();');
    expect(alternative?.descendantsOfType('preproc_error')[0]?.text).toContain('#error Unsupported');
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('preserves constructor initializers around directive-only groups', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  C(int value) {}
  C()
#if FAST
#if TRACE
#pragma warning disable CS0162
#endif
    : this(1)
#else
    : this(2)
#endif
#if TRACE
#pragma warning restore CS0162
#endif
  {}
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const constructor = tree.rootNode.descendantsOfType('constructor_declaration').at(-1);
    expect(constructor?.descendantsOfType('constructor_initializer').map((node) => node.text)).toEqual([
      ': this(1)',
      ': this(2)',
    ]);
    expect(constructor?.childForFieldName('body')?.text).toBe('{}');
  } finally {
    tree.delete();
    parser.delete();
  }
});
