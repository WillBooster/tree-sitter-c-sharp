# @willbooster/tree-sitter-c-sharp

[![npm version](https://img.shields.io/npm/v/@willbooster/tree-sitter-c-sharp.svg)](https://www.npmjs.com/package/@willbooster/tree-sitter-c-sharp)
[![license](https://img.shields.io/npm/l/@willbooster/tree-sitter-c-sharp.svg)](https://www.npmjs.com/package/@willbooster/tree-sitter-c-sharp)
[![Test](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test.yml/badge.svg)](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test.yml)
[![Test rust](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test-rust.yml/badge.svg)](https://github.com/WillBooster/tree-sitter-c-sharp/actions/workflows/test-rust.yml)
[![semantic-release](https://img.shields.io/badge/%20%20%F0%9F%93%A6%F0%9F%9A%80-semantic--release-e10079.svg)](https://github.com/semantic-release/semantic-release)
[![wbfy](https://img.shields.io/badge/wbfy-22.4.0-1e90ff.svg)](https://github.com/WillBooster/shared/tree/main/packages/wbfy)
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

Every `is` test uses `is_pattern_expression`. A type that is not a plain name (`x is int`, `x is T?`) is a
`type_pattern`, while a plain name (`x is T`, `x is List<int>`) is a `constant_pattern`, since a name alone cannot tell a
type from a constant.
A `conditional_access_expression` holds its receiver and the member or element binding after `?`; a member access,
invocation, or element access that follows applies to that `conditional_access_expression`.
The contextual type names `nint` and `nuint` use `identifier` nodes.

Preprocessor directives are extras, so they may appear between most tokens. Some tokens are decided by a scanner
lookahead across later tokens, which a directive interrupts, so a construct that depends on that lookahead can fail when
a directive splits it, for example the type arguments of a generic name in an expression (`Factory<` `#if` ... `>()`), a
conditional access (`value?` `#if` ... `.Name`), or the parameters of a lambda with modified parameters (`(ref value`
`#if` ... `) =>`). The scanner evaluates the conditions of `#if` and `#elif` as if every symbol were defined, and only
the branches that this keeps are parsed: each skipped span, from the first skipped directive through the directive line
of the next kept branch or the matching `#endif`, is one `preproc_inactive` node even when it holds several branches,
like the disabled text of the C# compiler. Branches that each hold a different part of one construct therefore parse,
while the declarations and statements of the dropped branches do not appear in the tree.

## Support Scope

This fork maintains only full parsing: valid input yields a correct tree, and invalid input yields `ERROR` or `MISSING`
nodes without crashing, hanging, or taking more than linear time. Incremental parsing is not supported, and no queries
(highlights, locals, injections, tags) are shipped. Node types, field names, and the trees that error recovery produces
may change; such changes are released as new major versions.

## Usage

The npm package ships `tree-sitter-c_sharp.wasm` for
[@willbooster/web-tree-sitter](https://www.npmjs.com/package/@willbooster/web-tree-sitter/v/23.1.0), which runs in Node.js, Bun,
browsers, and Cloudflare Workers.
The parser uses WillBooster ABI `0x5742000e`, which upstream Tree-sitter runtimes and pre-`23.1.0` WillBooster runtimes reject.
Require `@willbooster/web-tree-sitter` 23.1.0 or later in the `23.x` series, the full-parse runtime this package is tested with.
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
[willbooster-tree-sitter](https://crates.io/crates/willbooster-tree-sitter/23.1.0), the full-parse runtime this package is tested and
fuzzed with.
ABI `0x5742000e` rejects upstream's `tree-sitter` crate and pre-`23.1.0` WillBooster runtimes.
Require `willbooster-tree-sitter` 23.1.0 or later in the `23.x` series:

```sh
cargo add willbooster-tree-sitter@23.1.0 --rename tree-sitter
cargo add willbooster-tree-sitter-c-sharp --rename tree-sitter-c-sharp
```

```rust
let mut parser = tree_sitter::Parser::new();
parser.set_language(&tree_sitter_c_sharp::LANGUAGE.into())?;
```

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
