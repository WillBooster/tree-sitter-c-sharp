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
  lineStarts: number[];
  byteOffsets: Uint32Array;
}

/**
 * Omit symbols to round-trip written source without build metadata.
 * Pass symbols for exact branch ranges. Use [] for a build with no external definitions.
 * Parse code with web-tree-sitter and use byteOffsets[node.startIndex] for UTF-8.
 * All ranges and lineStarts use original UTF-8 bytes. A surrogate pair maps
 * both code units to the start of the corresponding source character.
 */
export function project(source: string, symbols?: string[]): Projection;

type SyncInput = BufferSource | WebAssembly.Module;
type Input = RequestInfo | URL | Response | SyncInput;

export function initSync(options: { module: SyncInput }): WebAssembly.Exports;
export default function init(options?: { module_or_path: Input | Promise<Input> }): Promise<WebAssembly.Exports>;
