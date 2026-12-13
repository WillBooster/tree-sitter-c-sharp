import init, { initSync as initialize } from './bindings.js';

export { project } from './bindings.js';

// wasm-bindgen checks the options prototype and the module constructor in its own realm.
export function initSync({ module }) {
  if (!(module instanceof WebAssembly.Module) && !(module instanceof ArrayBuffer) && !ArrayBuffer.isView(module)) {
    module = structuredClone(module);
  }
  return initialize({ module });
}

export default async function initializeAsync(options) {
  return init({ module_or_path: options?.module_or_path });
}
