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
  let input = await options?.module_or_path;
  const kind = Object.prototype.toString.call(input);
  if (kind === '[object URL]') input = input.href;
  else if (kind === '[object Request]' && !(input instanceof Request)) input = new Request(input);
  else if (kind === '[object Response]' && !(input instanceof Response)) {
    if (!input.ok) throw new Error(`failed to fetch Wasm: ${input.status} ${input.statusText} fetching '${input.url}'`);
    input = new Response(input.body, input);
  }
  return init({ module_or_path: input });
}
