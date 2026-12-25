import { Language, Parser } from '@willbooster/web-tree-sitter';
import { expect, test } from 'vitest';

test('retains raw interpolation expressions beside literal braces', async () => {
  await Parser.init();
  const parser = new Parser().setLanguage(await Language.load('tree-sitter-c_sharp.wasm'));
  try {
    for (const dollars of [2, 3, 4]) {
      for (const literalBraces of new Set([1, dollars - 1])) {
        const source = `var Longitude = 7;
var Latitude = 8;
var location = ${'$'.repeat(dollars)}"""
  You are at ${'{'.repeat(dollars + literalBraces)}Longitude${'}'.repeat(dollars)}, ${'{'.repeat(dollars)}Latitude${'}'.repeat(dollars + literalBraces)}
  """;`;
        const start = source.indexOf('{');
        const withoutLeadingBraces = source.slice(0, start) + source.slice(start + literalBraces);
        for (const text of [source, withoutLeadingBraces]) {
          const tree = parser.parse(text)!;
          try {
            expect(tree.rootNode.hasError).toBe(false);
            const expressions = tree.rootNode.descendantsOfType('interpolation');
            expect(expressions.map((node) => node.descendantsOfType('identifier').map((name) => name.text))).toEqual([
              ['Longitude'],
              ['Latitude'],
            ]);
            expect(
              expressions.flatMap((node) => node.descendantsOfType('interpolation_brace').map((brace) => brace.text))
            ).toEqual(['Longitude', 'Latitude'].flatMap(() => ['{'.repeat(dollars), '}', '}'.repeat(dollars - 1)]));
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

test('accepts format newlines in verbatim interpolated strings', async () => {
  await Parser.init();
  const parser = new Parser().setLanguage(await Language.load('tree-sitter-c_sharp.wasm'));
  try {
    for (const newline of ['\n', '\r\n', '\r', '\u0085', '\u2028', '\u2029']) {
      const source = `class C { string value = $@"{1:a${newline}b}"; }`;
      const tree = parser.parse(source)!;
      try {
        expect(tree.rootNode.hasError, JSON.stringify(source)).toBe(false);
        expect(tree.rootNode.descendantsOfType('interpolation_format_clause').map((node) => node.text)).toEqual([
          `:a${newline}b`,
        ]);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test('preserves interpolation format ranges with and without a format', async () => {
  await Parser.init();
  const parser = new Parser().setLanguage(await Language.load('tree-sitter-c_sharp.wasm'));
  try {
    for (const prefix of ['$"', '$@"', '$"""']) {
      for (const spacing of [' ', '\t', '\n', '\r\n', '\r']) {
        const closing = prefix === '$"""' ? '"""' : '"';
        for (const format of ['', ':D']) {
          const source = `class C { string value = ${prefix}{1${spacing}${format}}${closing}; }`;
          const tree = parser.parse(source)!;
          try {
            expect(tree.rootNode.hasError).toBe(false);
            expect(tree.rootNode.descendantsOfType('interpolation_format_clause').map((node) => node.text)).toEqual(
              format ? [format] : []
            );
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
