use super::{Branch, select};
use serde::Serialize;
use std::ops::Range;
use wasm_bindgen::prelude::*;

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct Projection<'a> {
    source: &'a str,
    code: String,
    excluded: Option<&'a [Range<usize>]>,
    definitions: Vec<Range<usize>>,
    branches: Vec<Branch>,
    tested_symbols: Vec<String>,
    line_starts: &'a [usize],
    #[serde(with = "serde_wasm_bindgen::preserve")]
    byte_offsets: js_sys::Uint32Array,
}

#[wasm_bindgen]
pub fn project(source: &str, symbols: Option<Vec<String>>) -> Result<JsValue, JsError> {
    let names = symbols
        .as_ref()
        .map(|v| v.iter().map(String::as_str).collect::<Vec<_>>());
    let projection = select(source, names.as_deref()).map_err(|e| JsError::new(&e))?;
    let excluded = projection.view.excluded();
    let mut code = String::with_capacity(source.len());
    let mut start = 0;
    for range in excluded.unwrap_or_default() {
        code.push_str(&source[start..range.start]);
        code.extend(source[range.clone()].encode_utf16().map(|_| ' '));
        start = range.end;
    }
    code.push_str(&source[start..]);

    let mut offsets = Vec::with_capacity(source.len() + 1);
    for (byte, c) in source.char_indices() {
        offsets.extend(std::iter::repeat_n(byte as u32, c.len_utf16()));
    }
    offsets.push(source.len() as u32);
    let mut tested_symbols: Vec<_> = projection.tested_symbols.into_iter().collect();
    tested_symbols.sort_unstable();
    Ok(serde_wasm_bindgen::to_value(&Projection {
        source,
        code,
        excluded,
        definitions: projection.definitions,
        branches: projection.branches,
        tested_symbols,
        line_starts: projection.view.line_index().starts(),
        byte_offsets: js_sys::Uint32Array::from(offsets.as_slice()),
    })?)
}
