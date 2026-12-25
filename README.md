# @willbooster/tree-sitter-c-sharp

[![npm version](https://img.shields.io/npm/v/@willbooster/tree-sitter-c-sharp.svg)](https://www.npmjs.com/package/@willbooster/tree-sitter-c-sharp)
[![license](https://img.shields.io/npm/l/@willbooster/tree-sitter-c-sharp.svg)](https://www.npmjs.com/package/@willbooster/tree-sitter-c-sharp)
[![Test](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test.yml/badge.svg)](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test.yml)
[![Test rust](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test-rust.yml/badge.svg)](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test-rust.yml)
[![semantic-release](https://img.shields.io/badge/%20%20%F0%9F%93%A6%F0%9F%9A%80-semantic--release-e10079.svg)](https://github.com/semantic-release/semantic-release)
[![wbfy](https://img.shields.io/badge/wbfy-22.13.0-1e90ff.svg)](https://github.com/WillBooster/shared/tree/main/packages/wbfy)
[![crates.io](https://img.shields.io/crates/v/willbooster-tree-sitter-c-sharp.svg)](https://crates.io/crates/willbooster-tree-sitter-c-sharp)

C# grammar for [tree-sitter](https://github.com/tree-sitter/tree-sitter), forked from
[tree-sitter/tree-sitter-c-sharp](https://github.com/tree-sitter/tree-sitter-c-sharp). We are grateful
to its authors and contributors. This is not an official release of that project.

This fork fixes parsing bugs and raises conformance with the
[C# language specification](https://learn.microsoft.com/en-us/dotnet/csharp/language-reference/language-specification/readme).

The grammar is based upon the Roslyn grammar with changes in order to:

- Deal with differences between the parsing technologies
- Work around some bugs in that grammar
- Handle `#if`, `#else`, `#elif`, `#endif` blocks
- Support syntax highlighting/parsing of fragments
- Simplify the output tree
- Reduce parser state count and complexity
- Be in-line with tree-sitter's convention where applicable

Known gaps:

- `var` and `await` cannot be used as identifiers everywhere they are valid
- `async`, `file`, `partial`, `required`, `safe`, and `closed` cannot name types, nor can `ascending` and `descending`
  name pattern variables

## Syntax trees

Every `is` test uses `is_pattern_expression`. A simple or dotted name that could denote a constant
(`x is T`, `x is System.String`) yields a `constant_pattern`. A name ending in type arguments
(`x is List<int>`, `x is System.Collections.Generic.List<int>`) yields a `type_pattern`, as do
`x is int`, `x is T?`, `x is T[]` and `x is global::T`.

A `conditional_access_expression` holds its receiver and the member or element binding after `?`; a member access,
invocation, or element access that follows applies to that `conditional_access_expression`.
The contextual type names `nint` and `nuint` use `identifier` nodes.

A `raw_string_literal` has no children. Every compound assignment operator is an `assignment_operator` node. In invalid
code, an expression followed by a stray `:` or query or pattern keyword, such as `(a where)`, is an
`invalid_expression`.

## Support Scope

This fork maintains only full parsing of open-source code, optimized for binary size and parse speed. The goal is a
correct tree, in linear time, for the open-source files that `script/parse-examples` pins. Syntax that none of those
files contains is out of scope and may yield `ERROR` or `MISSING` nodes or an incorrect tree; to get it supported,
open an issue that cites open-source code using it (repository, commit, path, and line). Any input parses without
crashing or failing to terminate. Invalid input may parse without `ERROR` or `MISSING` nodes.
Incremental parsing is not supported, and no queries (highlights, locals, injections, tags) are shipped. Node types,
field names, and the trees that error recovery produces may change; such changes are released as new major versions.

## Usage

The npm package ships `tree-sitter-c_sharp.wasm` for
[@willbooster/web-tree-sitter](https://www.npmjs.com/package/@willbooster/web-tree-sitter/v/55.0.0), which runs in Node.js, Bun,
browsers, and Cloudflare Workers.
The parser uses WillBooster ABI `0x57420015`, which upstream Tree-sitter runtimes and pre-`33.4.0` WillBooster runtimes reject.
Require `@willbooster/web-tree-sitter` in the range `^34.1.0 || ^36.0.3 || ^38.0.0 || ^52.0.2 || ^53.0.2 || ^54.0.0 || ^55.0.0`. The package tests use 55.0.0.
Install the runtime alongside the grammar when using the Wasm parser; it remains an optional peer for consumers that only use the grammar source.

In Node.js and Bun, load it from the package:

```js
import { fileURLToPath } from 'node:url';

import { Language, Parser } from '@willbooster/web-tree-sitter';

await Parser.init();
const parser = new Parser();
const wasmPath = fileURLToPath(import.meta.resolve('@willbooster/tree-sitter-c-sharp/tree-sitter-c_sharp.wasm'));
parser.setLanguage(await Language.load(wasmPath));
const tree = parser.parse('class Program {}\n');
```

In browsers, serve both `.wasm` files and load them by URL. With Vite:

```js
import cSharpUrl from '@willbooster/tree-sitter-c-sharp/tree-sitter-c_sharp.wasm?url';
import { Language, Parser } from '@willbooster/web-tree-sitter';
import runtimeUrl from '@willbooster/web-tree-sitter/web-tree-sitter.wasm?url';

await Parser.init({ locateFile: () => runtimeUrl });
const parser = new Parser();
parser.setLanguage(await Language.load(cSharpUrl));
```

In Cloudflare Workers, which do not allow compiling Wasm at run time, import both `.wasm` files as modules (Wrangler
compiles them at build time) and pass them to `Parser.init` and `Language.load`. This works with and without the
`nodejs_compat` flag:

```js
import cSharp from '@willbooster/tree-sitter-c-sharp/tree-sitter-c_sharp.wasm';
import { Language, Parser } from '@willbooster/web-tree-sitter';
import runtime from '@willbooster/web-tree-sitter/web-tree-sitter.wasm';

await Parser.init({ wasmModule: runtime });
const parser = new Parser();
parser.setLanguage(await Language.load(cSharp));
```

The package also ships the node types in `src/node-types.json`.
When extending the source grammar, use `grammar.js` and the files under `src/` from the same repository release tag.
Their external tokens and serialized scanner state must match.

In Rust, depend on the [crate](https://crates.io/crates/willbooster-tree-sitter-c-sharp) and on
[willbooster-tree-sitter](https://crates.io/crates/willbooster-tree-sitter/55.0.0), the full-parse runtime this package is tested and
fuzzed with.
ABI `0x57420015` rejects upstream's `tree-sitter` crate and pre-`33.4.0` WillBooster runtimes.
Use `willbooster-tree-sitter` 55.0.0 exactly. Cargo allows only one copy of the native library, so all grammar
crates in the same dependency graph must accept this version:

```sh
cargo add 'willbooster-tree-sitter@=55.0.0' --rename tree-sitter
cargo add willbooster-tree-sitter-c-sharp --rename tree-sitter-c-sharp
```

```rust
let mut parser = tree_sitter::Parser::new();
parser.set_language(&tree_sitter_c_sharp::LANGUAGE.into())?;
```

### Native release optimization

Native Rust release builds (optimization level 2 or 3) on macOS and Linux use Clang with the bundled profile to optimize
the grammar with `-Os` when the matching `llvm-profdata` tool is available. Set
`TREE_SITTER_NATIVE_PGO=1` to require the optimization, or `TREE_SITTER_NATIVE_PGO=0` to disable it. Debug builds,
cross-compilation, Wasm targets, custom CFLAGS, and explicitly selected non-Clang compilers retain the standard build.
`LLVM_PROFDATA` can specify the matching profile converter.

To refresh the profile, run `script/train-native-pgo <runtime-checkout> <language> <input-file>...` with a
WillBooster/tree-sitter checkout containing the native PGO trainer. Use language symbol suffixes `c_sharp`.
Train on representative input and evaluate performance on separate files.

### Selecting a C# build configuration

Use the same language for the written file and each selected build. In Rust, pass the view
directly to the parser. The original source stays available even when the tree skips an arm.

```rust
use tree_sitter_c_sharp::configuration::select;

let written = select(source, None)?;
let empty = select(source, Some(&[]))?;
let debug = select(source, Some(&["DEBUG"]))?;
let tree = parser.parse(&debug.view).unwrap();
let lines = debug.view.line_index();
let node = tree.root_node();
let original = &debug.view.source()[node.byte_range()];
let start = lines.point(node.start_byte()).unwrap();
```

With no configuration, `written.view.code()` returns the entire source, including
unfinished directives. Use this view to inspect syntax and round-trip the file.
It has no exclusions, selected branches, definitions or tested symbols. Read
`written.written_branches` in Rust or `written.writtenBranches` in JavaScript to
locate conditional arms without assigning activity. Each entry has the same
UTF-8 ranges and group index convention as a selected branch. Its `active` field
is `()` in Rust and `undefined` in JavaScript.

In disabled text, a conditional directive can end an arm even inside a
multiline comment or string. At the first such disagreement, the written scan
stops and marks the outermost open group through EOF in `written.ambiguous`.
Choose a build to locate arms in that suffix, including later independent
groups. The scan does not evaluate whether both readings are reachable.
Without a disagreement, an unfinished arm at EOF is marked ambiguous and
completed arms within it remain available. All ranges are half-open UTF-8
byte ranges. Explicit builds leave both written tables empty.

The written parser can miss an alternative when a comment in an impossible arm
extends across a directive. It checks each guard in isolation and tracks up to
six distinct symbol spellings per guard.

For exact branch ranges, pass symbols to `select(source, Some(symbols))` in Rust
or `project(source, symbols)` in JavaScript. An empty list evaluates directives
with no external definitions. In Rust, `configuration::project(source, symbols)` is shorthand for
`select(source, Some(symbols))`. Use `projection.view.source()`, `.code()` and `.excluded()`
to access the source, parser input and masked ranges.

The npm package includes an optional WebAssembly module built from the same Rust selector.
In a browser, serve its Wasm next to the JavaScript module or supply its URL to the initializer.
In Node.js, initialize it with the bytes.

```js
import { readFile } from 'node:fs/promises';

import { initSync, project } from '@willbooster/tree-sitter-c-sharp/configuration/index.js';

const url = import.meta.resolve('@willbooster/tree-sitter-c-sharp/configuration/index_bg.wasm');
initSync({ module: await readFile(new URL(url)) });
const written = project(source);
const empty = project(source, []);
const debug = project(source, ['DEBUG']);
const tree = parser.parse(debug.code);
const startByte = debug.byteOffsets[tree.rootNode.startIndex];
```

In JavaScript, `written.excluded` is `undefined`. A selected build has an array of
excluded ranges and a Boolean `active` on each branch. Web Tree-sitter uses UTF-16 indices. Use `byteOffsets` for both endpoints before
slicing UTF-8 bytes. All ranges are half-open offsets in the original UTF-8 text.
`lineStarts` and Rust's `line_index()` count CRLF as one break and recognize CR, LF, NEL, LS
and PS. Parser rows count only LF.

Branch ranges depend on the build. For example, a block comment can cover an
`#endif` in one build. When the opening delimiter is in disabled code, the same
`#endif` can end a conditional group. For an explicit build each entry in `branches`
identifies the first branch of its group by index, its directive line (excluding the
terminator), condition (absent for `#else`), body and selection. The body stops at the
next alternative or closing directive. Nested bodies overlap their parents. Use the
original source to round-trip all arms, including those left opaque in the written tree.

The selector evaluates `!`, `==`, `!=`, `&&`, `||`, parentheses and active `#define` and
`#undef` directives in source order. It masks these directives and inactive text with spaces,
preserving line breaks. Before compiling a selected build, copy each active `#define` and `#undef`
line from the original source back into a copy of the masked code.

In Rust, use each byte range in `definitions` directly. In JavaScript, masking a non-ASCII
character can change its UTF-8 byte length. For each `{ start, end }` in `definitions`, use
`const i = byteOffsets.indexOf(start)` and `const j = byteOffsets.indexOf(end)` to find the
UTF-16 indices shared by `source` and `code`. Replace the span from `i` up to but excluding
`j` in the copy with `source.slice(i, j)`.

`tested_symbols` (`testedSymbols` on the Web) collects the names consulted for that
build, including locally defined names. `external_symbols` (`externalSymbols` on the Web)
contains only names read from the build configuration before a local override.
Evaluate each candidate build with its own symbols
and retain those symbols with its results. Further builds can consult new symbols. Keep masked
ranges intact when formatting and validate edits in every affected build before writing them back.

## Development

```sh
mise install
bun install --frozen-lockfile
bun playwright install chromium
bun run build/ci
bun run verify
bun run test
cargo test
```

- [Parser generation and validation](docs/development.md): read before changing grammar inputs, runtime versions, or examples.

## References

- [C# language specification](https://learn.microsoft.com/en-us/dotnet/csharp/language-reference/language-specification/readme)
- [Official C# 8 Draft Language Spec](https://github.com/dotnet/csharpstandard/tree/draft-v8/standard) provides
  chapters that formally define the language grammar.
- [Roslyn C# language grammar export](https://github.com/dotnet/roslyn/blob/master/src/Compilers/CSharp/Portable/Generated/CSharp.Generated.g4)
- [SharpLab](https://sharplab.io) (web-based syntax tree playground based on Roslyn)
