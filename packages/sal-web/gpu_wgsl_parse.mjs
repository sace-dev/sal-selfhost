// Lightweight WGSL parser for `@vertex` input layout inference, stage validation, and entry extraction.
export const WGSL_TO_GLSL_TYPE = {
  f32: "float", i32: "int", u32: "uint", bool: "bool",
  "vec2<f32>": "vec2", vec2f: "vec2", "vec3<f32>": "vec3", vec3f: "vec3", "vec4<f32>": "vec4", vec4f: "vec4",
  "vec2<i32>": "ivec2", vec2i: "ivec2", "vec3<i32>": "ivec3", vec3i: "ivec3", "vec4<i32>": "ivec4", vec4i: "ivec4",
  "vec2<u32>": "uvec2", vec2u: "uvec2", "vec3<u32>": "uvec3", vec3u: "uvec3", "vec4<u32>": "uvec4", vec4u: "uvec4",
  "mat2x2<f32>": "mat2", mat2x2f: "mat2", "mat3x3<f32>": "mat3", mat3x3f: "mat3", "mat4x4<f32>": "mat4", mat4x4f: "mat4",
};
const WGSL_VERTEX_FORMATS = {
  f32: ["float32", 4], "vec2<f32>": ["float32x2", 8], "vec3<f32>": ["float32x3", 12], "vec4<f32>": ["float32x4", 16], "vec2<f16>": ["float16x2", 4], "vec4<f16>": ["float16x4", 8],
  i32: ["sint32", 4], "vec2<i32>": ["sint32x2", 8], "vec3<i32>": ["sint32x3", 12], "vec4<i32>": ["sint32x4", 16],
  u32: ["uint32", 4], "vec2<u32>": ["uint32x2", 8], "vec3<u32>": ["uint32x3", 12], "vec4<u32>": ["uint32x4", 16],
};
const VEC_SCALAR = { f: "f32", h: "f16", i: "i32", u: "u32" };
export const stripWgslComments = (code) => String(code).replace(/\/\*[\s\S]*?\*\//g, "").replace(/\/\/[^\n]*/g, "");
export const mapGlslType = (t) => { const c = String(t).replace(/\s+/g, ""); return WGSL_TO_GLSL_TYPE[c] ?? c; };
export const normalizeWgslType = (t) => { const c = String(t || "").replace(/\s+/g, ""), m = c.match(/^vec([234])([fhiu])$/); return m ? `vec${m[1]}<${VEC_SCALAR[m[2]]}>` : c; };
export const findStageEntryMatch = (clean, stage, entryName) => new RegExp(`@${stage}\\b[^{};]*?\\bfn\\s+${entryName.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")}\\s*\\(`, "g").exec(clean);
export function findMatchingDelim(text, start, openCh, closeCh) {
  for (let i = start, d = 0; i < text.length; i++) { if (text[i] === openCh) d++; else if (text[i] === closeCh && --d === 0) return i; }
  return -1; }
export function splitTopLevelCommas(text) {
  const out = []; let a = 0, p = 0, b = 0, s = 0;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (c === "<") a++; else if (c === ">") a = Math.max(0, a - 1);
    else if (c === "(") p++; else if (c === ")") p = Math.max(0, p - 1);
    else if (c === "{") b++; else if (c === "}") b = Math.max(0, b - 1);
    else if (c === "," && !a && !p && !b) { out.push(text.slice(s, i).trim()); s = i + 1; }
  }
  const tail = text.slice(s).trim(); if (tail) out.push(tail); return out;
}
export function hasBalancedDelims(text) {
  let b = 0, p = 0;
  for (let i = 0; i < text.length; i++) {
    if (text[i] === "{") b++; else if (text[i] === "}") { if (--b < 0) return false; }
    else if (text[i] === "(") p++; else if (text[i] === ")") { if (--p < 0) return false; }
  }
  return b === 0 && p === 0;
}
export function parseFieldDecl(raw) {
  const loc = raw.match(/@location\s*\(\s*(\d+)[iu]?\s*\)/), builtin = raw.match(/@builtin\s*\(\s*([A-Za-z_]\w*)\s*\)/);
  const stripped = raw.replace(/@[A-Za-z_]\w*(?:\s*\([^)]*\))?/g, "").trim(), colon = stripped.indexOf(":");
  if (colon < 0) return null;
  const name = stripped.slice(0, colon).trim(), wgslType = stripped.slice(colon + 1).replace(/\s+/g, "");
  return { location: loc ? Number(loc[1]) : null, builtin: builtin ? builtin[1] : null, name, wgslType, glslType: mapGlslType(wgslType) };
}
export function parseWgslStructs(clean) {
  const structs = new Map(), re = /\bstruct\s+([A-Za-z_]\w*)\s*\{/g;
  for (let m; (m = re.exec(clean)) !== null;) {
    const open = m.index + m[0].length - 1, close = findMatchingDelim(clean, open, "{", "}");
    if (close >= 0) { structs.set(m[1], splitTopLevelCommas(clean.slice(open + 1, close)).map(parseFieldDecl).filter(Boolean)); re.lastIndex = close + 1; }
  }
  return structs;
}
export function extractWgslEntry(clean, stage, entryName) {
  const m = findStageEntryMatch(clean, stage, entryName); if (!m) return null;
  const p0 = m.index + m[0].length - 1, p1 = findMatchingDelim(clean, p0, "(", ")");
  const b0 = p1 >= 0 ? clean.indexOf("{", p1) : -1, b1 = b0 >= 0 ? findMatchingDelim(clean, b0, "{", "}") : -1;
  if (b1 < 0) return null;
  const paramsRaw = clean.slice(p0 + 1, p1).trim(), retRaw = clean.slice(p1 + 1, b0).replace(/^\s*->\s*/, "").trim();
  const retLoc = retRaw.match(/@location\s*\(\s*(\d+)[iu]?\s*\)/), retBuiltin = retRaw.match(/@builtin\s*\(\s*([A-Za-z_]\w*)\s*\)/);
  const retType = retRaw.replace(/@[A-Za-z_]\w*(?:\s*\([^)]*\))?/g, "").replace(/\s+/g, "");
  return { params: paramsRaw ? splitTopLevelCommas(paramsRaw).map(parseFieldDecl).filter(Boolean) : [], retType, retGlsl: mapGlslType(retType), retLocation: retLoc ? Number(retLoc[1]) : null, retBuiltin: retBuiltin ? retBuiltin[1] : null, body: clean.slice(b0 + 1, b1).trim() };
}
function walkStageInputs(params, structs, label, onLoc) {
  const seen = new Set();
  const visit = (f, stack) => {
    if (f.builtin && f.location !== null) return `${label} '${f.name}' has both @builtin and @location`;
    if (f.builtin) return null;
    if (f.location !== null) { if (seen.has(f.location)) return `Duplicate ${label} @location(${f.location})`; seen.add(f.location); return onLoc(f); }
    if (!structs.has(f.wgslType)) return `${label} '${f.name}' missing @location or @builtin`;
    if (stack.has(f.wgslType)) return `Cyclic struct '${f.wgslType}'`;
    const next = new Set(stack); next.add(f.wgslType);
    for (const sf of structs.get(f.wgslType)) { const err = visit(sf, next); if (err) return err; }
    return null;
  };
  for (const p of params) { const err = visit(p, new Set()); if (err) return err; }
  return null; }
function buildVertexBuffers(vs, structs) {
  const raw = [];
  const err = walkStageInputs(vs.params, structs, "vertex input", (f) => {
    const info = WGSL_VERTEX_FORMATS[normalizeWgslType(f.wgslType)];
    if (!info) return `Unsupported vertex input type '${f.wgslType}' at @location(${f.location})`;
    raw.push({ shaderLocation: f.location, format: info[0], size: info[1] }); return null;
  });
  if (err || !raw.length) return err ? { ok: false, error: err, buffers: [] } : { ok: true, buffers: [] };
  let offset = 0;
  const attributes = raw.map((a) => { const item = { shaderLocation: a.shaderLocation, offset, format: a.format }; offset += a.size; return item; });
  return { ok: true, buffers: [{ arrayStride: offset, stepMode: "vertex", attributes }] };
}
export function parseWgslVertexLayout(code, vsEntry = "vs_main") {
  const clean = stripWgslComments(code), vs = extractWgslEntry(clean, "vertex", vsEntry);
  return vs ? buildVertexBuffers(vs, parseWgslStructs(clean)).buffers : []; }
function collectStageOutputs(entry, structs, label, requirePos) {
  const fields = !entry.retType ? [] : structs.has(entry.retType) ? structs.get(entry.retType) : [{ location: entry.retLocation, builtin: entry.retBuiltin, wgslType: entry.retType, name: label }];
  const locs = new Map(); let hasPos = false;
  for (const f of fields) {
    if (f.builtin && f.location !== null) return { error: `${label} '${f.name}' has both @builtin and @location` };
    if (requirePos && f.builtin === "position") { if (hasPos || normalizeWgslType(f.wgslType) !== "vec4<f32>") return { error: "Invalid @builtin(position) vertex output" }; hasPos = true; }
    else if (!requirePos && f.builtin === "frag_depth") return { error: "Fragment @builtin(frag_depth) requires a depth-stencil pipeline" };
    else if (f.location !== null) { if (locs.has(f.location)) return { error: `Duplicate ${label} @location(${f.location})` }; locs.set(f.location, normalizeWgslType(f.wgslType)); }
    else if (!f.builtin) return { error: `${label} '${f.name}' missing @location or @builtin` };
  }
  return requirePos && !hasPos ? { error: "Vertex entry missing @builtin(position) output" } : { locs };
}
export function validateWgslRenderStages(source, vsEntry = "vs_main", fsEntry = "fs_main") {
  if (!source || typeof source !== "string") return { ok: false, error: "Empty WGSL shader source" };
  const clean = stripWgslComments(source); if (!hasBalancedDelims(clean)) return { ok: false, error: "Unbalanced WGSL delimiters" };
  const structs = parseWgslStructs(clean), vs = extractWgslEntry(clean, "vertex", vsEntry), fs = extractWgslEntry(clean, "fragment", fsEntry);
  if (!vs || !fs) return { ok: false, error: !vs ? `Missing @vertex entry '${vsEntry}'` : `Missing @fragment entry '${fsEntry}'` };
  const vsIn = buildVertexBuffers(vs, structs); if (!vsIn.ok) return { ok: false, error: vsIn.error };
  const vsOut = collectStageOutputs(vs, structs, "vertex output", true); if (vsOut.error) return { ok: false, error: vsOut.error };
  const fsInErr = walkStageInputs(fs.params, structs, "fragment input", (f) => !vsOut.locs.has(f.location) ? `Fragment input @location(${f.location}) has no matching vertex output` : (vsOut.locs.get(f.location) === normalizeWgslType(f.wgslType) ? null : `Inter-stage @location(${f.location}) type mismatch`));
  if (fsInErr) return { ok: false, error: fsInErr };
  const fsOut = collectStageOutputs(fs, structs, "fragment output", false);
  if (fsOut.error) return { ok: false, error: fsOut.error };
  for (const loc of fsOut.locs.keys()) if (loc > 0) return { ok: false, error: "Fragment output location exceeds single color target 0" };
  return { ok: true, buffers: vsIn.buffers, hasColorOutput: fsOut.locs.has(0) };
}
