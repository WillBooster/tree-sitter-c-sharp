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
  const source = '#if DEBUG\r\n💡\r\n#else\r\nclass Café {}\r\n#endif';
  const written = project(source);
  expect(written.code).toBe(source);
  expect(written.branches[0]?.active).toBeUndefined();
  const build = project(source, []);
  const tree = parser.parse(build.code)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    const name = tree.rootNode.descendantsOfType('class_declaration')[0]!.childForFieldName('name')!;
    const bytes = new TextEncoder().encode(source);
    const span = bytes.subarray(build.byteOffsets[name.startIndex], build.byteOffsets[name.endIndex]);
    expect(new TextDecoder().decode(span)).toBe('Café');
    expect(build.lineStarts[name.startPosition.row]).toBe(build.branches[1]?.body.start);
  } finally {
    tree.delete();
    parser.delete();
  }
});
