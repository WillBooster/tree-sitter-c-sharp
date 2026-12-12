# @willbooster/tree-sitter-c-sharp

[![npm version](https://img.shields.io/npm/v/@willbooster/tree-sitter-c-sharp.svg)](https://www.npmjs.com/package/@willbooster/tree-sitter-c-sharp)
[![license](https://img.shields.io/npm/l/@willbooster/tree-sitter-c-sharp.svg)](https://www.npmjs.com/package/@willbooster/tree-sitter-c-sharp)
[![Test](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test.yml/badge.svg)](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test.yml)
[![Test rust](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test-rust.yml/badge.svg)](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test-rust.yml)
[![semantic-release](https://img.shields.io/badge/%20%20%F0%9F%93%A6%F0%9F%9A%80-semantic--release-e10079.svg)](https://github.com/semantic-release/semantic-release)
[![wbfy](https://img.shields.io/badge/wbfy-22.10.1-1e90ff.svg)](https://github.com/WillBooster/shared/tree/main/packages/wbfy)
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

## Syntax trees

Every `is` test uses `is_pattern_expression`. A name that could also be a constant, whether simple, generic, or dotted
(`x is T`, `x is List<int>`, `x is System.String`), is a `constant_pattern`; other types (`x is int`, `x is T?`,
`x is T[]`, `x is global::T`) are a `type_pattern`.
A `conditional_access_expression` holds its receiver and the member or element binding after `?`; a member access,
invocation, or element access that follows applies to that `conditional_access_expression`.
The contextual type names `nint` and `nuint` use `identifier` nodes.

## Support Scope

This fork maintains only full parsing, optimized for binary size and parse speed: valid code as found in real-world
projects yields a correct tree, rare valid syntax whose support would noticeably grow the parser may instead yield
`ERROR` or `MISSING` nodes, and valid code never yields an incorrect tree without them. Any input parses without
crashing, hanging, or taking more than linear time. Invalid input may parse without `ERROR` or `MISSING` nodes.
Incremental parsing is not supported, and no queries (highlights, locals, injections, tags) are shipped. Node types,
field names, and the trees that error recovery produces may change; such changes are released as new major versions.

## Usage

The npm package ships `tree-sitter-c_sharp.wasm` for
[@willbooster/web-tree-sitter](https://www.npmjs.com/package/@willbooster/web-tree-sitter/v/34.1.0), which runs in Node.js, Bun,
browsers, and Cloudflare Workers.
The parser uses WillBooster ABI `0x57420015`, which upstream Tree-sitter runtimes and pre-`34.1.0` WillBooster runtimes reject.
Require `@willbooster/web-tree-sitter` 34.1.0 through 33.x. The package tests use 34.1.0.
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
[willbooster-tree-sitter](https://crates.io/crates/willbooster-tree-sitter/34.1.0), the full-parse runtime this package is tested and
fuzzed with.
ABI `0x57420015` rejects upstream's `tree-sitter` crate and pre-`34.1.0` WillBooster runtimes.
Require `willbooster-tree-sitter` 34.1.0 through 33.x:

```sh
cargo add willbooster-tree-sitter@34.1.0 --rename tree-sitter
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

### Selecting a C# build configuration in Rust

Parse the original file with `LANGUAGE` for the written tree. To analyze one build, pass its
defined symbols to `configuration::project` and parse `view.code` with the same language.

```rust
let view = tree_sitter_c_sharp::configuration::project(source, &["DEBUG"])?;
let tree = parser.parse(&view.code).unwrap();
```

An empty slice selects a build with no external symbols defined. The projection evaluates
`!`, `==`, `!=`, `&&`, `||`, parentheses and active `#define` and `#undef` directives in source order.
It replaces conditional directives, symbol definitions and disabled text with spaces, preserving line endings and UTF-8
byte offsets. Read the original text from `view.source`, masked byte ranges from `view.excluded`,
active definition ranges from `view.definitions`, names consulted from `view.tested_symbols`,
names read from the build configuration from `view.external_symbols`,
and each arm's directive range, body range and selection from `view.branches`.
A selected tree describes that build alone. Recheck other configurations before applying edits
to shared text.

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
