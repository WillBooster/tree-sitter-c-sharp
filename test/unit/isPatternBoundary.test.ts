import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('parses intrinsic nameof as a constant pattern', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  const tree = parser.parse('var result = value is nameof(Type.Member);')!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    expect(tree.rootNode.descendantsOfType('constant_pattern').map((node) => node.text)).toEqual([
      'nameof(Type.Member)',
    ]);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps unguarded switch list patterns distinct from collection expressions', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const pattern of ['[]', '[1]', '[1, 2]', '[A.B]', '[nameof(value)]', '[1, ..]']) {
      for (const guard of ['', ' when ready']) {
        const source = `switch (value) { case ${pattern}${guard}: break; }`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const section = tree.rootNode.descendantsOfType('switch_section')[0]!;
          expect(section.namedChild(0)?.type, source).toBe('list_pattern');
          expect(section.namedChild(0)?.text).toBe(pattern);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves complete expressions through repeated pattern parentheses without singleton deconstruction', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const inner of ['1', '1 + 2', '1 | 2', 'null', 'A.B', 'int.MaxValue']) {
      for (const depth of [1, 2, 3, 5]) {
        const constant = `${'('.repeat(depth)}${inner}${')'.repeat(depth)}`;
        for (const source of [
          `var result = value is ${constant};`,
          `switch (value) { case ${constant}: break; }`,
          `var result = value is { Property: ${constant} };`,
          `var result = value is [${constant}];`,
        ]) {
          const tree = parser.parse(source)!;
          try {
            expect(tree.rootNode.hasError, source).toBe(false);
            expect(
              tree.rootNode.descendantsOfType('constant_pattern').map((node) => node.text.replaceAll(/^\(+|\)+$/g, '')),
              source
            ).toEqual([inner]);
            expect(
              tree.rootNode.descendantsOfType(['constant_pattern', 'parenthesized_pattern']).map((node) => node.text),
              source
            ).toContain(constant);
            expect(tree.rootNode.descendantsOfType('positional_pattern_clause'), source).toHaveLength(0);
          } finally {
            tree.delete();
          }
        }
      }
    }
    for (const pattern of ['((var item))', '((not null))', '((1 or 2))', '((> 1))']) {
      const tree = parser.parse(`var result = value is ${pattern};`)!;
      try {
        expect(tree.rootNode.hasError, pattern).toBe(false);
        expect(tree.rootNode.descendantsOfType('parenthesized_pattern').map((node) => node.text)).toContain(pattern);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves parenthesized qualified switch constant boundaries', () => {
  const parser = new Parser();
  parser.setLanguage(language);
  try {
    for (const depth of [1, 2, 3, 5]) {
      const pattern = `${'('.repeat(depth)}A.B${')'.repeat(depth)}`;
      const source = `switch (value) { case ${pattern}: break; }`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        const parsed = tree.rootNode.descendantsOfType('switch_section')[0]?.namedChild(0);
        expect(['constant_pattern', 'parenthesized_pattern'], source).toContain(parsed?.type);
        expect(parsed?.text, source).toBe(pattern);
        expect(tree.rootNode.descendantsOfType('positional_pattern_clause'), source).toHaveLength(0);
        expect(
          tree.rootNode.descendantsOfType('constant_pattern').map((node) => node.text.replaceAll(/^\(+|\)+$/g, ''))
        ).toEqual(['A.B']);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves parenthesized tuple-designation patterns and genuine positional clauses', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of ['(var (a, b))', '((var (a, _)))', '(((var (a, (b, c)))))']) {
      for (const source of [
        `var result = value is ${pattern};`,
        `var result = value is not ${pattern};`,
        `var result = value is { P: ${pattern} };`,
        `var result = value is [${pattern}];`,
        `var result = value switch { ${pattern} => 1, _ => 2 };`,
      ]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          expect(
            tree.rootNode.descendantsOfType('parenthesized_pattern').map((node) => node.text),
            source
          ).toContain(pattern);
        } finally {
          tree.delete();
        }
      }
    }
    for (const pattern of ['M(var (a, b))', '(var (a, b), other)', 'M() item']) {
      const tree = parser.parse(`var result = value is ${pattern};`)!;
      try {
        expect(tree.rootNode.hasError, pattern).toBe(false);
        expect(tree.rootNode.descendantsOfType('is_pattern_expression')[0]?.childForFieldName('pattern')?.type).toBe(
          'recursive_pattern'
        );
        expect(tree.rootNode.descendantsOfType('positional_pattern_clause').length, pattern).toBeGreaterThan(0);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves tuple-var patterns through negation and nested named positional clauses', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of [
      '(not (var (a, b)))',
      '((not (var (a, _))))',
      'Foo(Foo(var (a, b)))',
      'Foo(P: Foo(var (a, b)))',
    ]) {
      for (const source of [
        `var result = value is ${pattern};`,
        `var result = value is { P: ${pattern} };`,
        `var result = value is [${pattern}];`,
        `var result = value switch { ${pattern} => 1, _ => 2 };`,
      ]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          expect(tree.rootNode.descendantsOfType('var_pattern'), source).toHaveLength(1);
          expect(tree.rootNode.descendantsOfType('invocation_expression'), source).toHaveLength(0);
          if (pattern.startsWith('(')) {
            expect(
              tree.rootNode.descendantsOfType('parenthesized_pattern').map((node) => node.text),
              source
            ).toContain(pattern);
          }
        } finally {
          tree.delete();
        }
      }
    }
    const labeled = parser.parse('var result = value is { P: Foo(Label: Foo(var(a, b))) };')!;
    try {
      expect(labeled.rootNode.hasError).toBe(false);
    } finally {
      labeled.delete();
    }
    const call = parser.parse('var result = Foo(Foo(var(a, b)));')!;
    try {
      expect(call.rootNode.hasError).toBe(false);
      expect(call.rootNode.descendantsOfType('var_pattern')).toHaveLength(0);
      expect(call.rootNode.descendantsOfType('invocation_expression')).toHaveLength(3);
    } finally {
      call.delete();
    }
  } finally {
    parser.delete();
  }
});

test('accepts contextual identifiers before a qualified positional pattern name', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const name of [
      'nameof.C',
      'var.C',
      'nameof.A.B',
      'var.A.B',
      'nameof.C<T>',
      'var.C<T>',
      'global::nameof.C',
      'global::var.C',
    ]) {
      const pattern = `${name}(var item)`;
      for (const source of [
        `var result = value is ${pattern};`,
        `var result = value is ${pattern} && ready;`,
        `var result = value is not ${pattern};`,
        `var result = value is { P: ${pattern} };`,
        `var result = value is [${pattern}];`,
        `var result = value switch { ${pattern} => 1, _ => 2 };`,
      ]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const parsed = tree.rootNode.descendantsOfType('recursive_pattern').find((node) => node.text === pattern)!;
          expect(parsed.childForFieldName('type')?.text, source).toBe(name);
          expect(
            parsed.descendantsOfType('positional_pattern_clause').map((node) => node.text),
            source
          ).toEqual(['(var item)']);
          expect(parsed.descendantsOfType('invocation_expression'), source).toHaveLength(0);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('distinguishes contextual attribute targets from reserved keywords in collections', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const name of ['field', 'method', 'param', 'property', 'type', 'typevar']) {
      for (const source of [`var values = [${name}];`, `[${name}: Marker] class C { }`]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          if (source.startsWith('var')) {
            expect(tree.rootNode.descendantsOfType('collection_expression')[0]?.namedChild(0)?.text, source).toBe(name);
          } else {
            expect(tree.rootNode.descendantsOfType('attribute_target_specifier')[0]?.text, source).toBe(`${name}:`);
          }
        } finally {
          tree.delete();
        }
      }
    }
    for (const name of ['event', 'return']) {
      const source = `var values = [${name}];`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(true);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps name-shaped is types in later logical operands', () => {
  const parser = new Parser().setLanguage(language);

  try {
    for (const operator of ['||', '&&']) {
      for (const name of ['C', 'C<T>', '@nameof']) {
        const source = `var result = x is null ${operator} x is ${name} ? x : null;`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);

          const conditional = tree.rootNode.descendantsOfType('conditional_expression')[0]!;
          expect(conditional.childForFieldName('condition')?.text, source).toBe(`x is null ${operator} x is ${name}`);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('parses nested generic positional and parenthesized logical patterns', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const parameter of ['int item', 'var item']) {
      const source = `var result = value is Foo(A.Bar<T>(${parameter}, A.B)) matched;`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(
          tree.rootNode.descendantsOfType('recursive_pattern').map((node) => node.text),
          source
        ).toEqual([`Foo(A.Bar<T>(${parameter}, A.B)) matched`, `A.Bar<T>(${parameter}, A.B)`]);
        expect(
          tree.rootNode.descendantsOfType('constant_pattern').map((node) => node.text),
          source
        ).toEqual(['A.B']);
      } finally {
        tree.delete();
      }
    }
    for (const pattern of ['not (A.B or C.D)', 'not ((A.B or C.D))']) {
      const source = `var result = value is ${pattern};`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps parenthesized negated patterns inside is', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of ['(not A.B)', '((not A.B))', 'not (A.B or C.D)']) {
      const source = `var result = value is ${pattern};`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(tree.rootNode.descendantsOfType('is_pattern_expression')[0]?.text, source).toBe(`value is ${pattern}`);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves named singleton positional clauses', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const child of ['A.B', 'int item', 'var item']) {
      const pattern = `(Name: ${child})`;
      for (const source of [`var result = value is ${pattern};`, `var result = value is [${pattern}];`]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const positional = tree.rootNode.descendantsOfType('positional_pattern_clause');
          expect(
            positional.map((node) => node.text),
            source
          ).toEqual([pattern]);
          expect(positional[0]?.namedChildCount, source).toBe(1);
          expect(positional[0]?.namedChild(0)?.type, source).toBe('subpattern');
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps logical patterns inside nested generic positional patterns', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const pattern of ['A.B or C.D', 'A.B and C.D', 'A.B | 1 or C.D & 2', '(A.B | 1 or C.D & 2)'] as const) {
      for (const declaration of ['int item', 'var item']) {
        const source = `var result = value is Foo(A.Bar<T>(${declaration}, ${pattern})) matched;`;
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          expect(tree.rootNode.descendantsOfType('recursive_pattern')[0]?.text, source).toBe(
            `Foo(A.Bar<T>(${declaration}, ${pattern})) matched`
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

test('retains designations after completed untyped positional patterns', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const [clause, declarations] of [
      [
        '(int item, string name)',
        [
          ['int', 'item'],
          ['string', 'name'],
        ],
      ],
      ['(int item, C)', [['int', 'item']]],
      ['(Name: int item, Other: C)', [['int', 'item']]],
      ['(Name: int item)', [['int', 'item']]],
      ['(A.B, C.D)', []],
      ['(A.B<T>, C.D<U>)', []],
    ] as const) {
      const pattern = `${clause} matched`;
      for (const source of [
        `var result = value is ${pattern};`,
        `var result = value is ${pattern} && ready;`,
        `var result = value is not ${pattern};`,
        `var result = value is (${pattern});`,
        `var result = value is Foo(${pattern});`,
        `var result = value is { P: ${pattern} };`,
        `var result = value is [${pattern}];`,
        `var result = value switch { ${pattern} => 1, _ => 2 };`,
        `switch (value) { case ${pattern}: break; }`,
      ]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const parsed = tree.rootNode.descendantsOfType('recursive_pattern').find((node) => node.text === pattern)!;
          expect(parsed.childForFieldName('name')?.text, source).toBe('matched');
          expect(parsed.namedChildren.find((node) => node.type === 'positional_pattern_clause')?.text, source).toBe(
            clause
          );
          expect(
            parsed
              .descendantsOfType('declaration_pattern')
              .map((node) => [node.childForFieldName('type')?.text, node.childForFieldName('name')?.text]),
            source
          ).toEqual(declarations);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps bare slices in list patterns before guards and in nested owners', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const source of [
      'var r = x is [..];',
      'var r = x is [..] && done;',
      'var r = x is [..] || done;',
      'if (x is [..] && done) {}',
      'switch (x) { case [..] when ready: break; }',
      'var r = x switch { [..] when ready => 1, _ => 0 };',
      'var r = x is { Property: [..] };',
      'var r = x is Foo([..]) matched;',
      'var r = x is [[..]];',
      'var r = x is not [..];',
    ]) {
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(
          tree.rootNode.descendantsOfType('slice_pattern').map((node) => node.text),
          source
        ).toEqual(['..']);
        expect(
          tree.rootNode.descendantsOfType('list_pattern').some((node) => node.text === '[..]'),
          source
        ).toBe(true);
        const logical = tree.rootNode
          .descendantsOfType('binary_expression')
          .find((node) => ['&&', '||'].includes(node.childForFieldName('operator')?.text ?? ''));
        if (logical) expect(logical.childForFieldName('left')?.text, source).toBe('x is [..]');
      } finally {
        tree.delete();
      }
    }
    for (const [source, kind, text] of [
      ['var r = items[..];', 'range_expression', '..'],
      ['var r = [..items];', 'spread_element', '..items'],
    ] as const) {
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, source).toBe(false);
        expect(
          tree.rootNode.descendantsOfType(kind).map((node) => node.text),
          source
        ).toEqual([text]);
        expect(tree.rootNode.descendantsOfType('slice_pattern'), source).toHaveLength(0);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps logical pattern operands inside list slices', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const [pattern, kind] of [
      ['Foo and string', 'and_pattern'],
      ['string or null', 'or_pattern'],
      ['> 1 and < 5', 'and_pattern'],
      ['not null', 'negated_pattern'],
      ['Foo or Bar and Baz', 'or_pattern'],
    ] as const) {
      for (const source of [
        `var result = value is [.. ${pattern}];`,
        `var result = value is [1, .. ${pattern}, 2];`,
        `var result = value switch { [.. ${pattern}] => 1, _ => 0 };`,
      ]) {
        const tree = parser.parse(source)!;
        try {
          expect(tree.rootNode.hasError, source).toBe(false);
          const slice = tree.rootNode.descendantsOfType('slice_pattern')[0]!;
          expect(slice.text).toBe(`.. ${pattern}`);
          expect(slice.parent!.type).toBe('list_pattern');
          expect(slice.firstNamedChild!.type).toBe(kind);
          expect(slice.firstNamedChild!.text).toBe(pattern);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});
