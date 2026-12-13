import { Language, Parser } from '@willbooster/web-tree-sitter';
import { afterAll, beforeAll, expect, test } from 'vitest';

let language: Language;
let parser: Parser;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
  parser = new Parser().setLanguage(language);
});

afterAll(() => parser.delete());

test('preserves generic method headers, method groups, intrinsic operands, and ordinary type roles', () => {
  for (const source of [
    'class C { T F<T>(T value)=>value; int M()=>F<int>(1); }',
    'class A { public class B{} } class C { public class D{} static void F<T,U>(){} void M(){F<A.B,C.D>();C.F<A.B,C.D>();} }',
    'class C { static T F<T>(T value)=>value; object M(){var function=F<int>;return function;} }',
    'class C { string M()=>nameof(System.Collections.Generic.List<int>); }',
    'class C { int M()=>default(System.Func<int>)!(); }',
    'struct G<T>{} unsafe class C { int M()=>sizeof(G<int>); }',
    'class C { static T? F<T>() where T:class=>default; string? M()=>F<string>(); }',
    'class G<T>{} class C { G<int> M(){G<int> value=new();return value;} }',
    'class C { int M(object x) => x as Box<int, string>\n#if false\n]\n#endif\n+ 1; }',
    'class G<T>{} class C { bool M(object value)=>value is G<int> item; }',
    'class G<T>{} unsafe class C { delegate*<G<int>,G<int>> F; bool M(int value)=>value is >0; }',
    'unsafe class C { object M(object x) => x as Box<delegate* unmanaged[Stdcall]<ref int, void>[]>; }',
  ]) {
    const tree = parser.parse(source)!;
    try {
      expect(tree.rootNode.hasError, source).toBe(false);
      expect(tree.rootNode.descendantsOfType('generic_name').length, source).toBeGreaterThan(0);
    } finally {
      tree.delete();
    }
  }
});

test.each([
  ['List<Row>', 'Check(rows is List<Row>);'],
  ['Box<int, long>', 'class C { bool M(object x, T y) => x is Box<int, long>\n#if false\n]\n#endif\n> y; }'],
  ['A<int,C>', 'var result = (x is A<int,C> + d);'],
  [
    'Box<delegate* unmanaged[Cdecl]<void>[]>',
    'unsafe class C { bool M(object x) => x is Box<delegate* unmanaged[Cdecl]<void>[]>; }',
  ],
])('keeps %s as the complete type pattern of an is test', (type, source) => {
  const tree = parser.parse(source)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const pattern = tree.rootNode.descendantsOfType('is_pattern_expression')[0]?.childForFieldName('pattern');
    expect(pattern?.type).toBe('type_pattern');
    expect(pattern?.childForFieldName('type')?.text).toBe(type);
  } finally {
    tree.delete();
  }
});

test('retains colon-leading interpolation formats after generic method groups', () => {
  for (const [start, end] of [
    ['$"{', '}"'],
    ['$@"{', '}"'],
    ['$"""{', '}"""'],
  ]) {
    for (const format of [':x', ':']) {
      const expression = `${start}F<T>:${format}${end}`;
      const tree = parser.parse(`class C<T>{static int F<U>()=>1;string M()=>${expression};}`)!;
      try {
        expect(tree.rootNode.hasError, expression).toBe(false);
        expect(tree.rootNode.descendantsOfType('generic_name')[0]?.text, expression).toBe('F<T>');
        expect(tree.rootNode.descendantsOfType('interpolation_format_clause')[0]?.text, expression).toBe(`:${format}`);
      } finally {
        tree.delete();
      }
    }
  }
});
