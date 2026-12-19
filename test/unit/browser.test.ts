/// <reference types="vite/client" />
import { Language, Parser } from '@willbooster/web-tree-sitter';
import runtimeUrl from '@willbooster/web-tree-sitter/web-tree-sitter.wasm?url';
import { expect, test } from 'vitest';

import init, { project } from '../../configuration/index.js';
import configurationUrl from '../../configuration/index_bg.wasm?url';
import csharpUrl from '../../tree-sitter-c_sharp.wasm?url';

test('parses C# in a browser, loading the Wasm files over HTTP', async () => {
  await Parser.init({ locateFile: () => runtimeUrl });
  const parser = new Parser();
  parser.setLanguage(await Language.load(csharpUrl));
  await init({ module_or_path: configurationUrl });
  const comment = '// \uD800 and \uDFFF';
  const source = '#if DEBUG\r\n💡\r\n#else\r\nclass Café {}\r\n#endif\r\n' + comment;
  const written = project(source);
  expect(written.code).toBe(source);
  expect(written.excluded).toBeUndefined();
  expect(written.branches).toHaveLength(0);
  const bytes = new TextEncoder().encode(source);
  expect(
    written.writtenBranches.map(({ body, active }) => [
      new TextDecoder().decode(bytes.subarray(body.start, body.end)),
      active,
    ])
  ).toEqual([
    ['💡\r\n', undefined],
    ['class Café {}\r\n', undefined],
  ]);
  const prefix = '/* 💡\r\n#if NOT_A_GROUP\r\n*/\r\n';
  const uncertain = '#if A\r\n/*\r\n#endif\r\n#if false\r\n*/\r\n#endif\r\n';
  const mixed = project(prefix + uncertain + source);
  expect(mixed.ambiguous).toEqual([
    {
      start: new TextEncoder().encode(prefix).length,
      end: new TextEncoder().encode(prefix + uncertain + source).length,
    },
  ]);
  expect(mixed.writtenBranches).toHaveLength(0);
  expect(written.byteOffsets[source.length]).toBe(new TextEncoder().encode(source).length);
  const build = project(source, []);
  expect(build.source).toBe(source);
  expect(build.code.endsWith(comment)).toBe(true);
  expect(build.branches.map((arm) => arm.active)).toEqual([false, true]);
  expect(build.branches[0]!.condition).toEqual({ start: 4, end: 9 });
  expect(build.branches[1]!.condition).toBeUndefined();
  const tree = parser.parse(build.code)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const name = tree.rootNode.descendantsOfType('class_declaration')[0]!.childForFieldName('name')!;
    const span = bytes.subarray(build.byteOffsets[name.startIndex], build.byteOffsets[name.endIndex]);
    expect(new TextDecoder().decode(span)).toBe('Café');
    expect(build.lineStarts[name.startPosition.row]).toBe(build.branches[1]?.body.start);
  } finally {
    tree.delete();
    parser.delete();
  }
});
