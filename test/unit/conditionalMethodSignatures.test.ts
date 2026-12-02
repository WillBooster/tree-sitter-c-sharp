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
#if TRACE
#pragma warning disable CS0162
#endif
#error Unsupported
#error Missing dependency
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
    const unsupported = alternative?.childForFieldName('alternative');
    expect(unsupported?.descendantsOfType('preproc_error').map((node) => node.text.trim())).toEqual([
      '#error Unsupported',
      '#error Missing dependency',
    ]);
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
  C(bool defaultInitializer)
#if FAST
    : this(3)
#else
#pragma warning disable CS0162
#endif
  {}
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const [, constructor, optionalInitializer] = tree.rootNode.descendantsOfType('constructor_declaration');
    expect(constructor?.descendantsOfType('constructor_initializer').map((node) => node.text)).toEqual([
      ': this(1)',
      ': this(2)',
    ]);
    expect(constructor?.childForFieldName('body')?.text).toBe('{}');
    const optionalBranch = optionalInitializer?.descendantsOfType('preproc_else')[0];
    expect(optionalBranch?.descendantsOfType('preproc_pragma')[0]?.text.trim()).toBe('#pragma warning disable CS0162');
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('preserves directive-only groups before member bodies and ternary alternatives', () => {
  const parser = new Parser().setLanguage(language);
  const trivia = '\n#if TRACE\n#pragma warning disable CS0162\n#endif\n';
  const tree = parser.parse(`class C {
  ~C()${trivia}{}
  public static int operator +(C a, C b)${trivia}=> 1;
  public static implicit operator int(C a)${trivia}=> 1;
  int P { get${trivia}=> 1; }
  int M(bool ready) { return ready ? 0 :${trivia}1; }
  int N(bool ready) { return ready ? 0 :${trivia}
#if FAST${trivia}    2;
#else
    3;
#endif
  }
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const members = tree.rootNode.descendantsOfType([
      'destructor_declaration',
      'operator_declaration',
      'conversion_operator_declaration',
      'accessor_declaration',
    ]);
    expect(members.map((member) => member.childForFieldName('body')?.text)).toEqual(['{}', '=> 1', '=> 1', '=> 1']);
    expect(members.every((member) => member.namedChildren.some((node) => node.type === 'preproc_if'))).toBe(true);
    const alternatives = tree.rootNode.descendantsOfType('conditional_expression');
    expect(
      alternatives.map((expression) => expression.childrenForFieldName('alternative').map((node) => node.type))
    ).toEqual([['integer_literal'], ['preproc_if']]);
    expect(alternatives[0]?.parent?.children.some((node) => node.type === ';')).toBe(true);
    expect(
      alternatives.every((expression) => expression.namedChildren.some((node) => node.type === 'preproc_if'))
    ).toBe(true);
    const selectedAlternative = alternatives[1]?.childForFieldName('alternative');
    expect(selectedAlternative?.namedChildren.some((node) => node.type === 'preproc_if')).toBe(true);
    expect(selectedAlternative?.namedChildren.find((node) => node.type === 'integer_literal')?.text).toBe('2');
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps code after an expression directive on the following line', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const [type, consequence, operand, alternative] of [
      ['int', '0', '(1)', 'parenthesized_expression'],
      ['int[]', 'new int[0]', '[1, 2]', 'collection_expression'],
    ] as const) {
      for (const separator of [' ', '\n']) {
        const tree = parser.parse(`class C { ${type} M(bool ready) { return ready ? ${consequence} :
#if TRACE
// Trace this configuration separately.
#endif${separator}${operand}; } }`)!;
        try {
          expect(tree.rootNode.hasError).toBe(separator === ' ');
          if (separator === '\n') {
            const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
            expect(ternary?.childForFieldName('alternative')?.type).toBe(alternative);
          }
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('does not transfer a directive line start to a later token', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const separator of [' ', '\n']) {
      const tree = parser.parse(`class C {
#if PUBLIC
  public void M()
#else
  private void M()
#pragma warning restore CS0162
#endif${separator}#if FAST
  {}
#else
  {}
#endif
}`)!;
      try {
        expect(tree.rootNode.hasError).toBe(separator === ' ');
        if (separator === '\n') {
          const declaration = tree.rootNode.descendantsOfType('conditional_method_declaration')[0];
          expect(declaration?.childForFieldName('body')?.type).toBe('preproc_if');
        }
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps error-only member branches after conditional trivia', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const [directive, hasError] of [
      ['#error', false],
      ['#error // Unsupported', false],
      [String.raw`#error\generated\Config.props unavailable`, false],
      ['#errorCode', true],
      [String.raw`#error\u0041`, true],
    ] as const) {
      const tree = parser.parse(`class C {
  void M()
#if ENABLED
  {}
#else
#if TRACE
#pragma warning disable CS0162
#endif
${directive}
#endif
}`)!;
      try {
        expect(tree.rootNode.hasError).toBe(hasError);
        if (!hasError) {
          const method = tree.rootNode.descendantsOfType('method_declaration')[0];
          const alternative = method?.childForFieldName('body')?.childForFieldName('alternative');
          expect(alternative?.descendantsOfType('preproc_error').map((node) => node.text.trim())).toEqual([directive]);
        }
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('retains an initializer in an error-only constructor arm', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  C(int value) {}
  C()
#if ENABLED
    : this(1) {}
#else
    : this(2)
#error Missing implementation
#endif
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const constructor = tree.rootNode.descendantsOfType('constructor_declaration').at(-1);
    const alternative = constructor?.childForFieldName('body')?.childForFieldName('alternative');
    expect(alternative?.descendantsOfType('constructor_initializer').map((node) => node.text)).toEqual([': this(2)']);
    expect(alternative?.descendantsOfType('preproc_error').map((node) => node.text.trim())).toEqual([
      '#error Missing implementation',
    ]);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps a shared body after an error directive in its header', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class B {}
class C : B {
  C()
#if ENABLED
    : base()
#else
#error Unsupported
#endif
  {}
  void M<T>()
#if ENABLED
    where T : class
#else
#error Unsupported
#endif
  {}
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const constructor = tree.rootNode.descendantsOfType('constructor_declaration')[0];
    expect(constructor?.childForFieldName('body')?.text).toBe('{}');
    expect(constructor?.descendantsOfType('constructor_initializer').map((node) => node.text)).toEqual([': base()']);
    const method = tree.rootNode.descendantsOfType('method_declaration')[0];
    expect(method?.childForFieldName('body')?.text).toBe('{}');
    expect(method?.descendantsOfType('type_parameter_constraints_clause').map((node) => node.text)).toEqual([
      'where T : class',
    ]);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps conditional initializers beside error directives before a shared constructor body', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class B { protected B(int n) {} }
class C : B {
  C()
#if UNSUPPORTED_A
#error Unsupported A
    : base(1)
#elif UNSUPPORTED_B
    : base(2)
#error Unsupported B
#else
    : base(3)
#endif
  {}
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const constructor = tree.rootNode.descendantsOfType('constructor_declaration')[1];
    expect(constructor?.childForFieldName('body')?.text).toBe('{}');
    expect(constructor?.descendantsOfType('constructor_initializer').map((node) => node.text)).toEqual([
      ': base(1)',
      ': base(2)',
      ': base(3)',
    ]);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps branch terminators after a shared method arrow', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  static string Configuration() =>
#if UNSUPPORTED
#error Unsupported configuration
#elif DEBUG
    "debug";
#elif TRACE
    Format() + " traced";
#else
    "release";
#endif
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const method = tree.rootNode.descendantsOfType('method_declaration')[0];
    const body = method?.childForFieldName('body');
    expect(body?.type).toBe('arrow_expression_clause');
    expect(body?.descendantsOfType('preproc_error')[0]?.text.trim()).toBe('#error Unsupported configuration');
    expect(body?.descendantsOfType(';')).toHaveLength(3);
    expect(body?.descendantsOfType('preproc_else')[0]?.text).toContain('"release";');
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps ordinary branch diagnostics inside statements and argument lists', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`#if UNSUPPORTED
#error Unsupported configuration
#else
int result = 1;
#endif
class C {
  void M() {
    F(
#if UNSUPPORTED
#error Unsupported configuration
#else
      1, 2
#endif
    );
  }
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    expect(tree.rootNode.descendantsOfType('preproc_error')).toHaveLength(2);
    expect(tree.rootNode.descendantsOfType('argument')).toHaveLength(2);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('reports non-Boolean literals in conditional method bodies', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const [condition, shouldError] of [
      ["'x'", true],
      ['A == 1', true],
      ['!(A || false)', false],
    ] as const) {
      const tree = parser.parse(`class C {
  void M()
#if ${condition}
  {}
#else
  {}
#endif
}`)!;
      try {
        expect(tree.rootNode.hasError, condition).toBe(shouldError);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps a ternary operand after an error-only directive arm', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  int M(bool active) {
    int result = active ? 0 :
#if UNSUPPORTED
#error Unsupported configuration
#elif DEBUG
      1
#else
      2
#endif
      ;
    return result;
  }
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
    const operand = ternary?.childForFieldName('alternative');
    expect(operand?.type).toBe('preproc_if');
    expect(operand?.descendantsOfType('integer_literal').map((node) => node.text)).toEqual(['1', '2']);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps an ordinary shared expression terminator after a branch diagnostic', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const firstOperand of ['', '  1\n']) {
      const tail = `
#if UNSUPPORTED
#error Unsupported configuration
${firstOperand}#else
  2
#endif
  ;`;
      for (const body of [`=>${tail}`, `{ return active ? 0 :${tail} }`]) {
        const tree = parser.parse(`class C { int M(bool active) ${body} }`)!;
        try {
          expect(tree.rootNode.hasError, body).toBe(false);
          expect(tree.rootNode.descendantsOfType('preproc_error')[0]?.text.trim()).toBe(
            '#error Unsupported configuration'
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

test('keeps a signed return operand after branch-local directive trivia', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  int M(bool active) {
    return active ? 0 :
#if A
#if TRACE
#warning Debug build
#endif
      -1
#else
      2
#endif
      ;
  }
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
    const alternative = ternary?.childForFieldName('alternative');
    expect(alternative?.descendantsOfType('prefix_unary_expression')[0]?.text).toBe('-1');
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps following members in their shared-arrow branches', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  int M() =>
#if DEBUG
    1;
  int DebugMember() => 3;
#else
    2;
  int ReleaseMember() => 4;
#endif
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const method = tree.rootNode.descendantsOfType('method_declaration')[0];
    const conditional = method?.childForFieldName('body')?.descendantsOfType('preproc_if')[0];
    const firstMember = conditional?.namedChildren.find((node) => node.type === 'method_declaration');
    const secondMember = conditional?.childForFieldName('alternative')?.descendantsOfType('method_declaration')[0];
    expect(firstMember?.childForFieldName('name')?.text).toBe('DebugMember');
    expect(secondMember?.childForFieldName('name')?.text).toBe('ReleaseMember');
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps nested expression bodies after directive-only arrow groups', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  int M() =>
#if TRACE
#warning Trace build
#endif
#if A
#if B
    1;
#else
    2;
#endif
#else
    3;
#endif
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const method = tree.rootNode.descendantsOfType('method_declaration')[0];
    const body = method?.childForFieldName('body');
    const conditions = body?.descendantsOfType('preproc_if').map((node) => node.childForFieldName('condition')?.text);
    expect(conditions).toEqual(['TRACE', 'A', 'B']);
    expect(body?.descendantsOfType(';')).toHaveLength(3);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('keeps conditional expressions under the arrow fields of non-method bodies', () => {
  const parser = new Parser().setLanguage(language);
  const numeric = `=>
#if FEATURE
  1;
#else
  2;
#endif
`;
  const constructor = numeric.replace('1;', 'Set(1);').replace('2;', 'Set(2);');
  try {
    for (const [type, field, source] of [
      ['constructor_declaration', 'body', `class C { static void Set(int n) {} C() ${constructor} }`],
      ['local_function_statement', 'body', `class C { int M() { int L() ${numeric} return L(); } }`],
      ['accessor_declaration', 'body', `class C { int P { get ${numeric} } }`],
      ['property_declaration', 'value', `class C { int P ${numeric} }`],
    ] as const) {
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, type).toBe(false);
        const member = tree.rootNode.descendantsOfType(type)[0];
        const arrow = member?.childForFieldName(field);
        expect(arrow?.type, type).toBe('arrow_expression_clause');
        expect(arrow?.descendantsOfType(';'), type).toHaveLength(2);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps a ternary operand after a directive-only else arm', () => {
  const parser = new Parser().setLanguage(language);
  const tree = parser.parse(`class C {
  int M(bool active) {
    int result = active ? 0 :
#if TRACE
#pragma warning disable CS0162
#else
#pragma warning restore CS0162
#endif
      2;
    return result;
  }
}`)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const ternary = tree.rootNode.descendantsOfType('conditional_expression')[0];
    expect(ternary?.childForFieldName('alternative')?.text).toBe('2');
    expect(ternary?.descendantsOfType('preproc_pragma')).toHaveLength(2);
  } finally {
    tree.delete();
    parser.delete();
  }
});
