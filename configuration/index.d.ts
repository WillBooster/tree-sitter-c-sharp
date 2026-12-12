export type ByteRange = { start: number; end: number };

export interface Projection {
  source: string;
  code: string;
  excluded: ByteRange[] | undefined;
  definitions: ByteRange[];
  branches: {
    group: number;
    directive: ByteRange;
    condition: ByteRange | undefined;
    body: ByteRange;
    active: boolean;
  }[];
  testedSymbols: string[];
  externalSymbols: string[];
  lineStarts: number[];
  byteOffsets: Uint32Array;
}

/**
 * Omit symbols to round-trip written source without build metadata.
 * Pass symbols for exact branch ranges. Use [] for a build with no external definitions.
 * Explicit selection throws an Error synchronously for invalid symbols,
 * unmatched groups, invalid active definitions or invalid conditions it evaluates.
 * It records skipped conditions without evaluating them.
 * Parse code with web-tree-sitter and use byteOffsets[node.startIndex] for UTF-8.
 * All ranges and lineStarts use original UTF-8 bytes. A surrogate pair maps
 * both code units to the start of the corresponding source character.
 */
export function project(source: string, symbols?: string[]): Projection;

type WasmExports = typeof globalThis extends { WebAssembly: { Instance: { prototype: { exports: infer E } } } }
  ? E
  : Record<string, unknown>;
type Bytes = ArrayBuffer | Uint8Array;
type Payload = Response | Bytes;
type Input = string | Request | URL | Payload | Promise<Payload>;

export function initSync(options: { module: Bytes }): WasmExports;
/** Await a URL before passing it in. Only responses and bytes may be promised. */
export default function init(options?: { module_or_path: Input }): Promise<WasmExports>;
