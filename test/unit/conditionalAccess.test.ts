import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('binds conditional member and element access before surrounding operators', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const access of ['x?.Member', 'x?[0]']) {
      for (const expression of [
        `y || ${access}`,
        `y && ${access}`,
        `y + ${access}`,
        `y * ${access}`,
        `y ?? ${access}`,
        `y..${access}`,
        `!${access}`,
        `-${access}`,
        `await ${access}`,
        `(T)${access}`,
        `y ? ${access} : z`,
        `y ? z : ${access}`,
      ]) {
        const tree = parser.parse(`var result = ${expression};`)!;
        try {
          expect(tree.rootNode.hasError, expression).toBe(false);
          const nodes = tree.rootNode.descendantsOfType('conditional_access_expression');
          expect(
            nodes.map((node) => node.text),
            expression
          ).toEqual([access]);
          expect(nodes[0]?.childForFieldName('condition')?.text, expression).toBe('x');
        } finally {
          tree.delete();
        }
      }
    }
    for (const receiver of [
      '(x || y)',
      '(x)',
      '(x.Member)',
      '(this)',
      '((x))',
      '(x[0])',
      '__makeref(tr)',
      '__refvalue(tr, string)',
      '__refvalue(tr, string[])',
      '__reftype(tr)',
      'Get()',
      'x.Member',
      'x[0]',
      'new C()',
      'x!',
      'this',
      'base',
      'delegate { return 1; }',
      'stackalloc[] {1}',
    ]) {
      for (const suffix of ['?.Member', '?[0]']) {
        const tree = parser.parse(`var result = ${receiver}${suffix};`)!;
        try {
          expect(tree.rootNode.hasError, receiver).toBe(false);
          const node = tree.rootNode.descendantsOfType('conditional_access_expression')[0];
          expect(node?.childForFieldName('condition')?.text, receiver).toBe(receiver);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps ternary collection expressions distinct from conditional element binding', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const source of [
      'var result = c ? [1] : [2];',
      'class C { int[] M() { return x is T ? [1] : []; } }',
      'f(a ? [1] : [2]);',
      'var result = a ? b ? [c] : d : e;',
    ]) {
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(tree.rootNode.descendantsOfType('element_binding_expression'), source).toHaveLength(0);
        const conditionals = tree.rootNode.descendantsOfType('conditional_expression');
        expect(conditionals.at(-1)?.childForFieldName('consequence')?.type, source).toBe('collection_expression');
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('parses index initializer targets separately from ternary collection values', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  const tree = parser.parse('var result = new C { [key] = choose ? [1] : [2] };')!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    expect(tree.rootNode.descendantsOfType('collection_expression').map((node) => node.text)).toEqual(['[1]', '[2]']);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps conditional receivers inside pointer unary operands', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const prefix of ['*', '&']) {
      for (const receiver of ['x', 'x!', 'Get()', 'x.y', 'x[0]', '(x)', 'this']) {
        for (const suffix of ['?.Member', '?[0]']) {
          const source = `var result = ${prefix}${receiver}${suffix};`;
          const tree = parser.parse(source)!;
          try {
            expect(tree.rootNode.hasError, source).toBe(false);
            const access = tree.rootNode.descendantsOfType('conditional_access_expression')[0];
            expect(access?.childForFieldName('condition')?.text, source).toBe(receiver);
            expect(access?.parent?.type, source).toBe('prefix_unary_expression');
          } finally {
            tree.delete();
          }
        }
      }
    }
    for (const operand of ['*x!', '&Get()']) {
      const tree = parser.parse(`var result = ${operand} ? y : z;`)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        expect(tree.rootNode.descendantsOfType('conditional_expression')[0]?.childForFieldName('condition')?.text).toBe(
          operand
        );
      } finally {
        tree.delete();
      }
    }
    for (const receiver of ['x!', 'Get()']) {
      const tree = parser.parse(`var result = *(T*)${receiver}?.Member;`)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        const access = tree.rootNode.descendantsOfType('conditional_access_expression')[0];
        expect(access?.childForFieldName('condition')?.text).toBe(receiver);
        expect(access?.parent?.type).toBe('cast_expression');
        expect(access?.parent?.parent?.type).toBe('prefix_unary_expression');
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves parenthesized receiver categories across unary operators and pointer casts', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  const expressions = [
    'x',
    'x!',
    'Get()',
    'x.Member',
    'x[0]',
    'this',
    'base',
    'true',
    '1',
    '"s"',
    '$"s"',
    '(x,y)',
    'checked(x)',
    'unchecked(x)',
    'default(T)',
    'default',
    'typeof(T)',
    'sizeof(T)',
    '__makeref(x)',
    '__reftype(x)',
    '__refvalue(x,T)',
    'new C()',
    'new C[1]',
    'new { X=1 }',
    'new[] {1}',
    'new()',
    '[1]',
    'delegate { return 1; }',
    'stackalloc int[1]',
    'stackalloc[] {1}',
    'x+y',
    'x?y:z',
    'x??y',
    'x is T',
    'x as T',
    '(T)x',
    '(T*)x',
    'x=y',
    'await x',
    '!x',
    '-x',
    '&x',
    '*x',
    'x switch { _ => y }',
    'x with { A=1 }',
    '()=>x',
    '()=>{}',
    'from x in xs select x',
    'throw x',
  ];
  try {
    for (const expression of expressions) {
      for (const receiver of [`(${expression})`, `((${expression}))`]) {
        for (const prefix of ['', '*', '&', '-', '+', '!', '~', '^', 'await ', '++', '--', '*(T*)']) {
          for (const suffix of ['?.Member', '?[0]']) {
            const source = `var result = ${prefix}${receiver}${suffix};`;
            const tree = parser.parse(source)!;
            try {
              expect(tree.rootNode.hasError, source).toBe(false);
              const access = tree.rootNode.descendantsOfType('conditional_access_expression')[0];
              expect(access?.childForFieldName('condition')?.text, source).toBe(receiver);
            } finally {
              tree.delete();
            }
          }
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps nullable array conditions independent of enclosing nullable parameters', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  const contexts = [
    (parameters: string, body: string) => `class C { void M(${parameters}) { ${body} } }`,
    (parameters: string, body: string) => `class C { C(${parameters}) { ${body} } }`,
    (parameters: string, body: string) => `class C { void M() { void Local(${parameters}) { ${body} } } }`,
    (parameters: string, body: string) => `class C { void M() { var f = (${parameters}) => { ${body} }; } }`,
    (parameters: string, body: string) => `class C { object this[${parameters}] { get { ${body} return null; } } }`,
  ];
  const inputs = ['int n', 'int? n', 'List<int?> n', 'T?[] n', 'Func<int?,T> n', 'string? n', '(int?,T) n'].flatMap(
    (parameter) =>
      contexts.flatMap((context) =>
        ['', 'var prior = 1;'].flatMap((prefix) =>
          ['Gen?[]', 'N.T?[]', 'Gen?[,]'].flatMap((type) =>
            ['[0]', '[index]'].map((consequence) => ({
              condition: `o is ${type}`,
              consequence,
              source: context(`object o, bool b, ${parameter}`, `${prefix} var r = o is ${type} ? ${consequence} : b;`),
            }))
          )
        )
      )
  );
  try {
    for (const { source, condition, consequence } of inputs) {
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
        expect(ternary?.childForFieldName('condition')?.text, source).toBe(condition);
        expect(ternary?.childForFieldName('consequence')?.text, source).toBe(consequence);
        expect(ternary?.childForFieldName('alternative')?.text, source).toBe('b');
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('uses grammar identifier characters while proving nullable ownership', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const name of ['a\u0301', 'a\u203F', 'Ā', '變量', '𐐀', String.raw`a\u0301`, String.raw`a\u203f`]) {
      for (const [condition, alternative] of [
        ['x is T?[]', name],
        [`x is ${name}?[]`, 'fallback'],
        ['x is T?[]', `${name}?[0]`],
      ]) {
        const source = `var result = ${condition} ? [1] : ${alternative};`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
          expect(ternary?.childForFieldName('condition')?.text, source).toBe(condition);
          expect(ternary?.childForFieldName('consequence')?.text, source).toBe('[1]');
          expect(ternary?.childForFieldName('alternative')?.text, source).toBe(alternative);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('retains ternary collection access after nonprimary conditions', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const condition of [
      'x switch { _ => 1 }',
      'x with { A = 1 }',
      '1 + x switch { _ => 1 }',
      'x switch { _ => c ? 1 : 2 }',
      'x with { A = a?[0] }',
    ]) {
      for (const collection of ['[1]', '[a, b]', '[..a]', '[]']) {
        const consequence = `${collection}?[0]`;
        const source = `var result = ${condition} ? ${consequence} : d;`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
          expect(ternary?.childForFieldName('condition')?.text, source).toBe(condition);
          const access = ternary?.childForFieldName('consequence');
          expect(access?.text, source).toBe(consequence);
          expect(access?.type, source).toBe('conditional_access_expression');
          expect(access?.childForFieldName('condition')?.text, source).toBe(collection);
          expect(ternary?.childForFieldName('alternative')?.text, source).toBe('d');
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('allows supported Unicode separators after speculative identifiers', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const name of ['a', 'a\u0301', String.raw`a\u0301`]) {
      for (const gap of ['\u00A0', '\u3000', '\uFEFF', '\u0085', '\u2028', '\u2029']) {
        const source = `var result = x is T?[] ? [1] : ${name}${gap};`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
          expect(ternary?.childForFieldName('condition')?.text, source).toBe('x is T?[]');
          expect(ternary?.childForFieldName('alternative')?.text, source).toBe(name);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps access questions inside type-test conditional arguments', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const condition of ['x is not null', 'x is null', 'x is T', '(x is not null)']) {
      for (const consequence of ['c', 'c()', 'new C()']) {
        const inner = `b?[0] ? ${consequence} : a?.b`;
        const expression = `f?[${condition} ? ${inner} : x]`;
        const tree = parser.parse(`var result = ${expression};`)!;
        try {
          expect(tree.rootNode.hasError, expression).toBe(false);
          const conditionals = tree.rootNode.descendantsOfType('conditional_expression');
          expect(
            conditionals.map((node) => node.childForFieldName('condition')?.text),
            expression
          ).toEqual([condition, 'b?[0]']);
          expect(conditionals[0]?.childForFieldName('consequence')?.text, expression).toBe(inner);
          expect(
            tree.rootNode.descendantsOfType('conditional_access_expression').map((node) => node.text),
            expression
          ).toEqual([expression, 'b?[0]', 'a?.b']);
        } finally {
          tree.delete();
        }
      }
    }
    for (const receiver of ['(x switch { _ => 1 })', '(x with { A = 1 })']) {
      const expression = `${receiver}?[0]`;
      const tree = parser.parse(`var result = ${expression};`)!;
      try {
        expect(tree.rootNode.hasError, expression).toBe(false);
        expect(tree.rootNode.descendantsOfType('conditional_expression'), expression).toHaveLength(0);
        expect(tree.rootNode.descendantsOfType('conditional_access_expression')[0]?.text).toBe(expression);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves question ownership in siblings after numeric nullable chains', () => {
  const parser = new Parser().setLanguage(language);
  const first = 'a is T?[] ? 1 : 0';
  const second = 'a is U?[] ? [1]?[0] : d';
  try {
    for (const source of [
      `var result = F(${first}, ${second});`,
      `var result = F((${first}), ${second});`,
      `var result = [${first}, ${second}];`,
      `var first = ${first}; var second = ${second};`,
    ]) {
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(
          tree.rootNode
            .descendantsOfType('conditional_expression')
            .map((node) => node.childForFieldName('condition')?.text),
          source
        ).toEqual(['a is T?[]', 'a is U?[]']);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('assigns later ternary colons before consuming conditional element access', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const receiver of ['a?[0]', 'a?.b?[0]', 'a?[0]?.b']) {
      for (const type of ['T', 'int']) {
        for (const [consequence, alternative] of [
          ['b', 'c'],
          ['b ? d : e', 'c'],
          ['b', 'c ? d : e'],
        ]) {
          const condition = `${receiver} is ${type}`;
          const expression = `${condition} ? ${consequence} : ${alternative}`;
          for (const wrapped of [expression, `F(${expression})`, `flag ? ${expression} : z`]) {
            const tree = parser.parse(`var r = ${wrapped};`)!;
            try {
              expect(tree.rootNode.hasError, wrapped).toBe(false);
              const conditional = tree.rootNode
                .descendantsOfType('conditional_expression')
                .find((node) => node.childForFieldName('condition')?.text === condition);
              expect(conditional?.childForFieldName('consequence')?.text, wrapped).toBe(consequence);
              expect(conditional?.childForFieldName('alternative')?.text, wrapped).toBe(alternative);
              expect(
                conditional?.childForFieldName('condition')?.descendantsOfType('conditional_access_expression')[0]
                  ?.text,
                wrapped
              ).toBe(receiver);
            } finally {
              tree.delete();
            }
          }
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('retains collection ternaries when a later question belongs to a nullable type', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const consequence of ['[0] is T?', '[0] is T? ? b : c']) {
      const expression = `a ? ${consequence} : d`;
      for (const wrapped of [expression, `F(${expression})`, `flag ? ${expression} : z`]) {
        const tree = parser.parse(`var r = ${wrapped};`)!;
        try {
          expect(tree.rootNode.hasError, wrapped).toBe(false);
          const conditional = tree.rootNode
            .descendantsOfType('conditional_expression')
            .find((node) => node.childForFieldName('condition')?.text === 'a');
          expect(conditional?.childForFieldName('consequence')?.text, wrapped).toBe(consequence);
          expect(conditional?.childForFieldName('alternative')?.text, wrapped).toBe('d');
          expect(tree.rootNode.descendantsOfType('conditional_access_expression'), wrapped).toHaveLength(0);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves access proof after a completed ordinary ternary with nested questions', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const arm of ['f(a ? 1 : 2)', '(a ? 1 : 2)', 'a[b ? 1 : 2]']) {
      const expression = `c ? ${arm} : a?[0] is T ? b : c`;
      for (const wrapped of [expression, `F(${expression})`, `flag ? ${expression} : z`]) {
        const tree = parser.parse(`var r = ${wrapped};`)!;
        try {
          expect(tree.rootNode.hasError, wrapped).toBe(false);
          const conditionals = tree.rootNode.descendantsOfType('conditional_expression');
          const final = conditionals.at(-1)!;
          expect(final.childForFieldName('condition')?.text, wrapped).toBe('a?[0] is T');
          expect(final.childForFieldName('consequence')?.text, wrapped).toBe('b');
          expect(final.childForFieldName('alternative')?.text, wrapped).toBe('c');
          expect(
            tree.rootNode.descendantsOfType('conditional_access_expression').map((node) => node.text),
            wrapped
          ).toEqual(['a?[0]']);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves receiver proof through collection arms and argument boundaries', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const receiver of ['a?[0]', 'a?[0]?[i]', 'a?[0]?.b']) {
      for (const consequence of ['b', '[1]', '[]']) {
        for (const alternative of [
          'c is int',
          'new X().Y',
          'delegate { }',
          'stackalloc int[1]',
          'from x in xs select x',
        ]) {
          const condition = `${receiver} is T`;
          const expression = `${condition} ? ${consequence} : ${alternative}`;
          for (const wrapped of [`F(${expression}, d)`, `flag ? ${expression} : z`]) {
            const tree = parser.parse(`var r = ${wrapped};`)!;
            try {
              expect(tree.rootNode.hasError, wrapped).toBe(false);
              const conditional = tree.rootNode
                .descendantsOfType('conditional_expression')
                .find((node) => node.childForFieldName('condition')?.text === condition);
              expect(conditional?.childForFieldName('consequence')?.text, wrapped).toBe(consequence);
              expect(conditional?.childForFieldName('alternative')?.text, wrapped).toBe(alternative);
              expect(
                conditional?.childForFieldName('condition')?.descendantsOfType('conditional_access_expression')[0]
                  ?.text,
                wrapped
              ).toBe(receiver);
            } finally {
              tree.delete();
            }
          }
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves alternative access after a type test with a question-free true arm', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const condition of ['o is Foo', 'o is int', '(d is T)']) {
      for (const consequence of [
        'x',
        '@x',
        'α /* comment */',
        'x.y',
        'this.y',
        'Foo.Bar',
        'x.y()',
        'x()',
        'x[0]',
        '(x)',
        '-x',
        'nameof(x)',
        '"s"',
        'x as Y',
        'x is U',
      ]) {
        for (const receiver of ['args?[0]', 'args?[0]?[i]', 'args?[0]?.M']) {
          const alternative = `${receiver} is T ? y : z`;
          const expression = `${condition} ? ${consequence} : ${alternative}`;
          const tree = parser.parse(`var r = ${expression};`)!;
          try {
            expect(tree.rootNode.hasError, expression).toBe(false);
            const outer = tree.rootNode.descendantsOfType('conditional_expression')[0]!;
            expect(outer.childForFieldName('condition')?.text, expression).toBe(condition);
            expect(outer.childForFieldName('consequence')?.text, expression).toBe(
              consequence.replace(' /* comment */', '')
            );
            const inner = outer.childForFieldName('alternative')!;
            expect(inner.type, expression).toBe('conditional_expression');
            expect(inner.childForFieldName('condition')?.text, expression).toBe(`${receiver} is T`);
            expect(
              inner.childForFieldName('condition')?.descendantsOfType('conditional_access_expression')[0]?.text,
              expression
            ).toBe(receiver);
            expect(inner.childForFieldName('consequence')?.text, expression).toBe('y');
            expect(inner.childForFieldName('alternative')?.text, expression).toBe('z');
          } finally {
            tree.delete();
          }
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps later nullable logical patterns out of ternary colon counts', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of [
      'T? and U',
      'T? or U',
      'int? and not U',
      'T? and { P: 1 }',
      'T? and 1',
      'T? or "s"',
      'T? /* question */ or /* operand */ @U',
    ]) {
      for (const expression of [
        `y ? a ? b : c ? [a] : d ? [] : x is ${pattern} : w`,
        `flag ? a?[0] is T ? b : x is ${pattern} : w`,
      ]) {
        const tree = parser.parse(`var r = ${expression};`)!;
        try {
          expect(tree.rootNode.hasError, expression).toBe(false);
          const conditionals = tree.rootNode.descendantsOfType('conditional_expression');
          const access = expression.startsWith('flag');
          expect(
            conditionals.map((node) => node.childForFieldName('condition')?.text),
            expression
          ).toEqual(access ? ['flag', 'a?[0] is T'] : ['y', 'a', 'c', 'd']);
          const last = conditionals.at(-1)!;
          expect(last.childForFieldName('consequence')?.text, expression).toBe(access ? 'b' : '[]');
          expect(last.childForFieldName('alternative')?.text, expression).toBe(`x is ${pattern}`);
          expect(
            tree.rootNode.descendantsOfType('conditional_access_expression').map((node) => node.text),
            expression
          ).toEqual(access ? ['a?[0]'] : []);
          expect(tree.rootNode.descendantsOfType('nullable_type'), expression).toHaveLength(1);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves conditional accesses across directives and later nullable operands', () => {
  const parser = new Parser().setLanguage(language);
  const expressions = [
    `c ? [
#if DEBUG
1
#endif
] : []`,
    `items?[
#if DEBUG
0
#else
1
#endif
]`,
    `c ? [
// note
#region r
1
#endregion
] : []`,
    `a?[b ?
#if X
c
#else
d
#endif
:e]`,
    'list?[0] != null ? (int?)list[0] : null',
    '(x?[1] ? 1 : typeof(T?))',
    'M(a?[0] ? default(int?) : null)',
    'M(a?[0] ?? (int?)3)',
  ];
  try {
    for (const expression of expressions) {
      const source = `class C { void M() { var y = ${expression}; } }
class Following {}`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(
          tree.rootNode.descendantsOfType('class_declaration').map((node) => node.childForFieldName('name')?.text),
          source
        ).toEqual(['C', 'Following']);
        if (expression.includes('?[')) {
          expect(tree.rootNode.descendantsOfType('conditional_access_expression'), source).toHaveLength(1);
        } else {
          expect(tree.rootNode.descendantsOfType('conditional_expression'), source).toHaveLength(1);
        }
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});
