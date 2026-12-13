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

export default async function initializeAsync(options) {
  const input = options?.module_or_path;
  const pending = typeof input?.then === 'function' ? Promise.resolve(input) : undefined;
  // A caller's fetch can reject even when cached exports make the loader skip the getter.
  void pending?.catch(() => {});
  return init({
    get module_or_path() {
      return pending ? pending.then(normalize) : normalize(input);
    },
  });
}

function normalize(input) {
  if (isForeign(input, globalThis.URL, 'href')) return input.href;
  if (isForeign(input, globalThis.Request, 'method')) return new Request(input);
  if (isForeign(input, globalThis.Response, 'status')) {
    if (!input.ok) throw new Error(`failed to fetch Wasm: ${input.status} ${input.statusText} fetching '${input.url}'`);
    return new Response(input.body, input);
  }
  return input;
}

function isForeign(input, type, property) {
  if (!type || input instanceof type) return false;
  try {
    // Web IDL getters check the receiver across realms even with a custom Symbol.toStringTag.
    Reflect.get(type.prototype, property, input);
    return true;
  } catch {
    return false;
  }
}
