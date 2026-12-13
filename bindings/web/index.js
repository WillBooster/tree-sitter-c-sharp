import init, { initSync as initialize } from './bindings.js';

export { project } from './bindings.js';

// wasm-bindgen reads options only on a cache miss and checks constructors in its own realm.
export function initSync(options) {
  return initialize({
    get module() {
      const { module } = options;
      if (module instanceof WebAssembly.Module || module instanceof ArrayBuffer || ArrayBuffer.isView(module)) return module;
      return structuredClone(module);
    },
  });
}

export default function initializeAsync(options) {
  return init({
    get module_or_path() {
      return normalize(options?.module_or_path);
    },
  });
}

function normalize(input) {
  const kind = Object.prototype.toString.call(input);
  if (kind === '[object Promise]') return input.then(normalize);
  if (kind === '[object URL]') return input.href;
  if (kind === '[object Request]' && !(input instanceof Request)) return new Request(input);
  if (kind === '[object Response]' && !(input instanceof Response)) {
    if (!input.ok) throw new Error(`failed to fetch Wasm: ${input.status} ${input.statusText} fetching '${input.url}'`);
    return new Response(input.body, input);
  }
  return input;
}
