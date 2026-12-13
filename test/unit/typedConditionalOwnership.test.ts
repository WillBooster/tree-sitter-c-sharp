import { Language, Parser } from '@willbooster/web-tree-sitter';
import { beforeAll, expect, test } from 'vitest';

let language: Language;

beforeAll(async () => {
  await Parser.init();
  language = await Language.load('tree-sitter-c_sharp.wasm');
});

test('retains a later type-tested conditional after an ambiguous binding chain', () => {
  const parser = new Parser().setLanguage(language);
  const prefix = '/* 日本語? */ var r = a?[0] is T ? b?[0] ? [1] : y : ';
  const following = ' class Following {}';
  try {
    for (const condition of ['c', 'c is T']) {
      const tail = `${condition} ? f : g;`;
      const source = prefix + tail + following;
      const fresh = parser.parse(source)!;
      try {
        expect(fresh.rootNode.hasError, source).toBe(false);
        const alternatives = fresh.rootNode
          .descendantsOfType('conditional_expression')
          .filter((node) => node.startIndex === prefix.length);
        expect(alternatives, source).toHaveLength(1);
        const alternative = alternatives[0]!;
        expect(alternative.endIndex, source).toBe(prefix.length + tail.length - 1);
        const expected = [condition, 'f', 'g'].map((text) => {
          const start = source.indexOf(text, prefix.length);
          return [text, start, start + text.length];
        });
        expect(
          ['condition', 'consequence', 'alternative'].map((field) => {
            const node = alternative.childForFieldName(field)!;
            return [node.text, node.startIndex, node.endIndex];
          }),
          source
        ).toEqual(expected);
        const declaration = fresh.rootNode.descendantsOfType('class_declaration')[0]!;
        expect(
          [declaration.text, declaration.parent?.type, declaration.startIndex, declaration.endIndex],
          source
        ).toEqual(['class Following {}', 'compilation_unit', source.indexOf('class Following {}'), source.length]);
      } finally {
        fresh.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps incomplete enclosing-rank context from changing the following class', () => {
  const parser = new Parser().setLanguage(language);
  const prefix = 'var r = f(' + 'a ? '.repeat(3) + 'g(x is T?[] ? [1] : c) ? '.repeat(3) + 'z';
  const malformed = prefix + '); class Following {}';
  const corrected = prefix + ' : 0'.repeat(6) + '); class Following {}';
  try {
    for (const source of [malformed, corrected]) {
      const fresh = parser.parse(source)!;
      try {
        expect(fresh.rootNode.hasError, source).toBe(source === malformed);
        expect(
          fresh.rootNode
            .descendantsOfType('class_declaration')
            .map((node) => [node.text, node.startIndex, node.endIndex, node.hasError]),
          source
        ).toEqual([['class Following {}', source.lastIndexOf('class Following {}'), source.length, false]]);
      } finally {
        fresh.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps invocation ownership with different arguments and enclosing conditionals', () => {
  const parser = new Parser().setLanguage(language);
  const target = 'a is T[]?[] ? [1] : c';
  const base = `var r = flag ? x is T?[,] ? f(${target}, ${target}, ${target}) : a?[0] : end; class Following {}`;
  const changed = [
    base.replace(`${target})`, 'y=>y)'),
    base.replace(': a?[0] : end', ': a : end'),
    base.replace('x is T?[,] ?', 'x ?'),
    base.replace(`${target})`, 'from y in ys orderby y, y.Q select y)'),
  ];
  try {
    for (const source of [base, ...changed]) {
      const fresh = parser.parse(source)!;
      try {
        expect(fresh.rootNode.hasError, source).toBe(false);
        expect(
          fresh.rootNode
            .descendantsOfType('class_declaration')
            .map((node) => [node.text, node.startIndex, node.endIndex]),
          source
        ).toEqual([['class Following {}', source.lastIndexOf('class Following {}'), source.length]]);
      } finally {
        fresh.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('keeps nullable array tests separate from nested empty collection arms', () => {
  const parser = new Parser().setLanguage(language);
  const source = 'var r = o is Box?[] && new C().Flag ? ready ? [] : first : fallback;';
  const tree = parser.parse(source)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    expect(
      tree.rootNode.descendantsOfType('conditional_expression').map((node) => node.childForFieldName('condition')?.text)
    ).toEqual(['o is Box?[] && new C().Flag', 'ready']);
  } finally {
    tree.delete();
    parser.delete();
  }
});

test('never exchanges a type-tested collection arm with an index in its sum', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const index of ['items ? [0]', 'items ? /* index */ [0]', 'items?[0]']) {
      for (const operand of [index, `(${index})`]) {
        const source = `var result = o is Box[] ? [1] + ${operand} : fallback;`;
        const tree = parser.parse(source)!;
        try {
          const root = tree.rootNode;
          if (operand === index && root.hasError) continue;
          expect(root.hasError, source).toBe(false);
          expect(
            root.descendantsOfType('conditional_expression')[0]?.childForFieldName('condition')?.text,
            source
          ).toBe('o is Box[]');
          expect(
            root.descendantsOfType('conditional_access_expression').map((node) => node.text),
            source
          ).toEqual([index]);
        } finally {
          tree.delete();
        }
      }
    }
  } finally {
    parser.delete();
  }
});

test('separates typed switch guards from the following label', () => {
  const parser = new Parser().setLanguage(language);
  try {
    for (const [guard, kind] of [
      ['o is int ? Ready() : otherwise', 'conditional_expression'],
      ['o is not T*[] ? (Ready()) : otherwise', 'pointer_type'],
      ['o is int ? [] : otherwise', 'collection_expression'],
      ['o is Box?[\n#if false\n/*\n#endif\n] + settings ?? true : fallback', 'collection_expression'],
      ['o is Box ? [] + value ? data as int?[,] != null : ok : fallback', 'collection_expression'],
      ['o is Box ? [] + new int?[] { 1 } : fallback', 'collection_expression'],
      ['o is Box ? [] + new Pair<int, int>?[size] : fallback', 'collection_expression'],
      ['o is Box ? [] + value + new int?[size].Length > 0 : fallback', 'collection_expression'],
      ['o is Box ? [] + value is int?[] and not null : fallback', 'collection_expression'],
      ['o is (X, Y) ?[] : otherwise', 'collection_expression'],
      ['a.b ? [A][B] () => x : y', 'conditional_expression'],
      ['o as int? [] ? [] is not null', 'as_expression'],
    ] as const) {
      const tree = parser.parse(`switch (o) { case var _ when ${guard}: Done: break; }`)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        expect(tree.rootNode.descendantsOfType(kind)).toHaveLength(1);
        expect(tree.rootNode.descendantsOfType('labeled_statement').map((node) => node.text)).toEqual(['Done: break;']);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});
