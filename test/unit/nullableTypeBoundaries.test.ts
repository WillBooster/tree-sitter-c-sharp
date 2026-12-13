import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('parses completed-pattern question proofs before conditional and coalescing operators', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of ['(T)', '[1, 2]', '{ X: T }']) {
      for (const expression of [`a is ${pattern} ? b?[0] : c?[0]`, `a is ${pattern} ?? b?[0]`]) {
        const source = `var 名 = ${expression};`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps nullable named tuple alternatives outside the preceding type test', () => {
  assertAlternatives([
    'y as (int? a, string b)',
    'y as (int a, string? b)',
    'y as (int? a, string? b)',
    'y as List<(int? a, string b)>',
    'y as ((int? a, string b) nested, int? count)',
    'y as (int? @item, string? item\u0301)',
    'y as (int?[] items, string? name)',
  ]);
});

test('completes nullable as-types before binary operators and type tests', () => {
  assertAlternatives([
    ...['==', '!=', '<', '<=', '>', '>=', '&&', '||', '|', '%', '<<', '>>'].map((operator) => `a as T? ${operator} b`),
    'a as T? is U',
    'a as T? as U',
    'a as T? is not null',
    '(a as T?) == b',
    'a as T?[] == b',
    'o is int?\n#if false\n/*\n#endif\n[\n#if true\n#endif\n]',
    'o is int?[\n#line 6\n,]',
    'a as T? ?? b',
    'a?[0] as T? != b',
    'a?[0] as T? && b',
    'a?[0] as T? is U',
    'a?[0] as T? as U',
  ]);
});

test('keeps nullable local functions across directives in the header', () => {
  const parser = new Parser().setLanguage(language);
  const gap = '\n#if false\n>)\n#endif\n';
  const literal = '$"{@"\n#if false\n"}"';
  const tree = parser.parse(
    `class C { void M() { C? Build${gap}<${gap}T>${gap}(${gap}T arg, string s = ${literal})\n#line 100\n=> null; } }`
  )!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const [local] = tree.rootNode.descendantsOfType('local_function_statement');
    expect(local?.descendantsOfType('nullable_type').map((type) => type.text)).toEqual(['C?']);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('preserves nullable ownership before function-pointer calling conventions', () => {
  assertAlternatives([
    'a as delegate*<int, void>',
    'a as delegate* managed<int, void>',
    'a as delegate* unmanaged<int, void>',
    'a as delegate* unmanaged[Cdecl]<int, void>',
    'a as delegate* unmanaged[Stdcall, SuppressGCTransition]<int, void>',
    'a as delegate* /* convention */ unmanaged [Cdecl] <int, void>',
  ]);
});

test.each([
  'T?\n#if false\nunused;\n#endif\nvalue\n#line hidden\n= null;',
  'T? value\n#if true\n#endif\n;',
  'T?\n#if false\nunused\n#else\nvalue\n#endif\n= null;',
  'T?\n#if false\nunused\n#else\nvalue\n#endif\n#line hidden\n= null;',
])('keeps a nullable declaration across directives in %j', (source) => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(source)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const declaration = tree.rootNode.descendantsOfType('variable_declaration')[0]!;
    expect(declaration.childForFieldName('type')?.type).toBe('nullable_type');
    expect(declaration.descendantsOfType('variable_declarator')[0]?.childForFieldName('name')?.text).toBe('value');
  } finally {
    tree.delete();
    parser.delete();
  }
});

function assertAlternatives(alternatives: string[]): void {
  const parser = new Parser().setLanguage(language);
  try {
    for (const alternative of alternatives) {
      const source = `var result = x is T?[] ? [1] : ${alternative};`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        const conditional = tree.rootNode.descendantsOfType('conditional_expression')[0];
        expect(conditional?.childForFieldName('condition')?.text, source).toBe('x is T?[]');
        expect(conditional?.childForFieldName('consequence')?.text, source).toBe('[1]');
        expect(conditional?.childForFieldName('alternative')?.text, source).toBe(alternative);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
}

test('isolates nullable switch-arm question state from later statements and methods', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of ['T?[]', 'T?[] item', 'U?[]', 'T[]', 'T[,]', 'T', '_']) {
      for (const value of ['1', 'a?.b', 'c ? 1 : 2']) {
        const source = `class C {
          object M1(object v) { return v switch { ${pattern} => ${value}, _ => 2 }; }
          void M2(object a, object b, object x) {
            var mid = 1;
            var result = x is T ? [1] : a is U?[] ? [a] : b;
          }
        }`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const result = tree.rootNode
            .descendantsOfType('variable_declarator')
            .find((node) => node.childForFieldName('name')?.text === 'result');
          expect(
            result
              ?.descendantsOfType('conditional_expression')
              .map((node) => [node.childForFieldName('condition')?.text, node.childForFieldName('consequence')?.text]),
            source
          ).toEqual([
            ['x is T', '[1]'],
            ['a is U?[]', '[a]'],
          ]);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves enclosing ternaries while switch and with operands replay their delimiters', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const value of ['a', 'a?.b', 'c ? 1 : 2']) {
      for (const operand of [`v switch { T?[] => ${value}, _ => 2 }`, `v with { P = ${value} }`]) {
        const source = `var result = flag ? ${operand} : x is U?[] ? [a] : b;`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const conditionals = tree.rootNode.descendantsOfType('conditional_expression');
          expect(conditionals[0]?.childForFieldName('condition')?.text, source).toBe('flag');
          expect(conditionals[0]?.childForFieldName('consequence')?.text, source).toBe(operand);
          const alternative = conditionals[0]?.childForFieldName('alternative');
          expect(alternative?.type, source).toBe('conditional_expression');
          expect(alternative?.childForFieldName('condition')?.text, source).toBe('x is U?[]');
          expect(alternative?.childForFieldName('consequence')?.text, source).toBe('[a]');
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves nested expression conditions after generic type tests', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const condition of ['x is U', 'x as U', 'x is null', 'x < y', 'x == y', 'x != y', 'x is U value']) {
      const tree = parser.parse(`var result = a is List<T> ? ${condition} ? b : c?[0] : e;`)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        const [outer, inner] = tree.rootNode.descendantsOfType('conditional_expression');
        expect(outer!.childForFieldName('condition')!.text).toBe('a is List<T>');
        expect(inner!.childForFieldName('condition')!.text).toBe(condition);
        expect(inner!.childForFieldName('alternative')!.text).toBe('c?[0]');
        expect(outer!.childForFieldName('alternative')!.text).toBe('e');
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('finishes nullable type tests before conditional logical operators', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const operator of ['&&', '||']) {
      const tree = parser.parse(`var result = a is T? ${operator} b ? c ? [1] : 1 : [1];`)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        const [outer, inner] = tree.rootNode.descendantsOfType('conditional_expression');
        expect(outer!.childForFieldName('condition')!.text).toBe(`a is T? ${operator} b`);
        expect(inner!.childForFieldName('condition')!.text).toBe('c');
        expect(tree.rootNode.descendantsOfType('nullable_type')[0]!.text).toBe('T?');
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('retains nullable operands before relational and unary is-patterns', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const receiver of ['o as int?', 'x is int?', 'o as List<int>?', 'o as int?[]']) {
      for (const pattern of ['> 0', '< 0 or > 5', '-1', '>= 1', '^1', '-x']) {
        const expression = `${receiver} is ${pattern}`;
        const tree = parser.parse(`var result = ${expression};`)!;
        try {
          expect(tree.rootNode.hasError, expression).toBe(false);
          const outer = tree.rootNode.descendantsOfType('is_pattern_expression')[0]!;
          expect(outer.text).toBe(expression);
          expect(outer.childForFieldName('expression')!.text).toBe(receiver);
          expect(outer.childForFieldName('pattern')!.text).toBe(pattern);
          expect(tree.rootNode.descendantsOfType('conditional_expression')).toHaveLength(0);
          expect(tree.rootNode.descendantsOfType('nullable_type')).toHaveLength(1);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps a nullable reference return type on the lambda across disabled text', () => {
  const parser = new Parser().setLanguage(language);
  const body = 'ref flag ? ref first : ref second';
  const tree = parser.parse(`var read = ref Item?\n#if false\n)\n#endif\n() => ${body};`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const [lambda] = tree.rootNode.descendantsOfType('lambda_expression');
    expect(lambda?.childForFieldName('type')?.text).toBe('ref Item?');
    expect(lambda?.childForFieldName('body')?.text).toBe(body);
  } finally {
    tree.delete();
    parser.delete();
  }
});
