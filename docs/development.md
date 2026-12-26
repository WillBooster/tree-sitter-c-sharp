# Parser generation and validation

## Regenerate the parser

Use `script/tree-sitter` for CLI commands so generation and native parsing match the runtime locked in `Cargo.lock`.
Keep the Web runtime in `package.json` at the same version; `test/unit/runtimeVersion.test.ts` checks this contract.
The first CLI invocation downloads a matching release binary or builds it with Cargo; the source build needs the CMake pinned in `mise.toml`.

After changing the runtime version, grammar, scanner, or `tree-sitter.json`, run `bun run build/ci` and commit the generated `src/` files.

When updating the generator, check the ABI in `src/parser.c` against the minimum supported runtimes.
Use a separate Cargo project with a path dependency on this grammar and an exact dependency on the minimum
`willbooster-tree-sitter` release. Load the language and parse a configuration's `SourceView`.
With the minimum `@willbooster/web-tree-sitter` peer, call `parser.setLanguage(await Language.load(wasm))`
and check that `parser.parse('class C {}')` returns a tree without errors. The ABI check runs in `setLanguage`.
When the ABI changes, set both minimums to the first compatible releases and update the Rust ABI assertion.

## Refresh example results

Run `script/parse-examples` after changing the grammar or clone pins, and review changes to `script/known-failures.txt` before committing.
The script's cloned checkouts are disposable; keep local work elsewhere.

## Browser and Workers checks

Install Chromium once with `bun playwright install chromium` before running `test/unit/browser.test.ts`.
Run `test/unit/workers.test.ts` to exercise both Workers compatibility modes.
