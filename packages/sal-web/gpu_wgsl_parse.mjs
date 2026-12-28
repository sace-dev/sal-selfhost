// Lightweight WGSL parser for `@vertex` input layout inference and stage entry extraction.
export const WGSL_TO_GLSL_TYPE = {
  f32: "float", i32: "int", u32: "uint", bool: "bool",
  "vec2<f32>": "vec2", vec2f: "vec2", "vec3<f32>": "vec3", vec3f: "vec3", "vec4<f32>": "vec4", vec4f: "vec4",
  "vec2<i32>": "ivec2", vec2i: "ivec2", "vec3<i32>": "ivec3", vec3i: "ivec3", "vec4<i32>": "ivec4", vec4i: "ivec4",
  "vec2<u32>": "uvec2", vec2u: "uvec2", "vec3<u32>": "uvec3", vec3u: "uvec3", "vec4<u32>": "uvec4", vec4u: "uvec4",
  "mat2x2<f32>": "mat2", mat2x2f: "mat2", "mat3x3<f32>": "mat3", mat3x3f: "mat3", "mat4x4<f32>": "mat4", mat4x4f: "mat4",
};
const WGSL_VERTEX_FORMATS = {
  f32: ["float32", 4], "vec2<f32>": ["float32x2", 8], vec2f: ["float32x2", 8], "vec3<f32>": ["float32x3", 12], vec3f: ["float32x3", 12],
  "vec4<f32>": ["float32x4", 16], vec4f: ["float32x4", 16], "vec2<f16>": ["float16x2", 4], vec2h: ["float16x2", 4], "vec4<f16>": ["float16x4", 8], vec4h: ["float16x4", 8],
  i32: ["sint32", 4], "vec2<i32>": ["sint32x2", 8], vec2i: ["sint32x2", 8], "vec3<i32>": ["sint32x3", 12], vec3i: ["sint32x3", 12], "vec4<i32>": ["sint32x4", 16], vec4i: ["sint32x4", 16],
  u32: ["uint32", 4], "vec2<u32>": ["uint32x2", 8], vec2u: ["uint32x2", 8], "vec3<u32>": ["uint32x3", 12], vec3u: ["uint32x3", 12], "vec4<u32>": ["uint32x4", 16], vec4u: ["uint32x4", 16],
};

export const stripWgslComments = (code) => String(code).replace(/\/\*[\s\S]*?\*\//g, "").replace(/\/\/[^\n]*/g, "");
export const mapGlslType = (wgslType) => { const c = String(wgslType).replace(/\s+/g, ""); return WGSL_TO_GLSL_TYPE[c] ?? c; };

export function findMatchingDelim(text, start, openCh, closeCh) {
  let depth = 0;
  for (let i = start; i < text.length; i++) {
    if (text[i] === openCh) depth++;
    else if (text[i] === closeCh) { depth--; if (depth === 0) return i; }
  }
  return -1;
}

export function splitTopLevelCommas(text) {
  const out = []; let angle = 0, paren = 0, brace = 0, start = 0;
  for (let i = 0; i < text.length; i++) {
    const ch = text[i];
    if (ch === "<") angle++; else if (ch === ">") angle = Math.max(0, angle - 1);
    else if (ch === "(") paren++; else if (ch === ")") paren = Math.max(0, paren - 1);
    else if (ch === "{") brace++; else if (ch === "}") brace = Math.max(0, brace - 1);
    else if (ch === "," && angle === 0 && paren === 0 && brace === 0) { out.push(text.slice(start, i).trim()); start = i + 1; }
  }
  const tail = text.slice(start).trim();
  if (tail) out.push(tail);
  return out;
}

export function hasBalancedDelims(text) {
  let brace = 0, paren = 0;
  for (let i = 0; i < text.length; i++) {
    if (text[i] === "{") brace++; else if (text[i] === "}") { brace--; if (brace < 0) return false; }
    else if (text[i] === "(") paren++; else if (text[i] === ")") { paren--; if (paren < 0) return false; }
  }
  return brace === 0 && paren === 0;
}

export function parseFieldDecl(raw) {
  const loc = raw.match(/@location\s*\(\s*(\d+)\s*\)/), builtin = raw.match(/@builtin\s*\(\s*([A-Za-z_]\w*)\s*\)/);
  const stripped = raw.replace(/@[A-Za-z_]\w*(?:\s*\([^)]*\))?/g, "").trim(), colon = stripped.indexOf(":");
  if (colon < 0) return null;
  const name = stripped.slice(0, colon).trim(), wgslType = stripped.slice(colon + 1).replace(/\s+/g, "");
  return { location: loc ? Number(loc[1]) : null, builtin: builtin ? builtin[1] : null, name, wgslType, glslType: mapGlslType(wgslType) };
}

export function parseWgslStructs(clean) {
  const structs = new Map(), re = /\bstruct\s+([A-Za-z_]\w*)\s*\{/g;
  let m;
  while ((m = re.exec(clean)) !== null) {
    const open = m.index + m[0].length - 1, close = findMatchingDelim(clean, open, "{", "}");
    if (close < 0) continue;
    structs.set(m[1], splitTopLevelCommas(clean.slice(open + 1, close)).map(parseFieldDecl).filter(Boolean));
    re.lastIndex = close + 1;
  }
  return structs;
}

export function findStageEntryMatch(clean, stage, entryName) {
  const esc = entryName.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
  return new RegExp(`@${stage}\\b[^{}]*?\\bfn\\s+${esc}\\s*\\(`, "g").exec(clean);
}

export function extractWgslEntry(clean, stage, entryName) {
  const m = findStageEntryMatch(clean, stage, entryName);
  if (!m) return null;
  const p0 = m.index + m[0].length - 1, p1 = findMatchingDelim(clean, p0, "(", ")");
  if (p1 < 0) return null;
  const b0 = clean.indexOf("{", p1), b1 = b0 >= 0 ? findMatchingDelim(clean, b0, "{", "}") : -1;
  if (b1 < 0) return null;
  const paramsRaw = clean.slice(p0 + 1, p1).trim();
  const retType = clean.slice(p1 + 1, b0).replace(/^\s*->\s*/, "").replace(/@[A-Za-z_]\w*(?:\s*\([^)]*\))?/g, "").replace(/\s+/g, "");
  return { params: paramsRaw ? splitTopLevelCommas(paramsRaw).map(parseFieldDecl).filter(Boolean) : [], retType, retGlsl: mapGlslType(retType), body: clean.slice(b0 + 1, b1).trim() };
}

export function parseWgslVertexLayout(code, vsEntry = "vs_main") {
  const clean = stripWgslComments(code), structs = parseWgslStructs(clean), vs = extractWgslEntry(clean, "vertex", vsEntry);
  if (!vs) return [];
  const rawAttrs = [];
  const collect = (field) => {
    if (field.builtin) return;
    if (field.location !== null) { const info = WGSL_VERTEX_FORMATS[field.wgslType]; if (info) rawAttrs.push({ shaderLocation: field.location, format: info[0], size: info[1] }); }
    else if (structs.has(field.wgslType)) { for (const f of structs.get(field.wgslType)) collect(f); }
  };
  for (const param of vs.params) collect(param);
  if (rawAttrs.length === 0) return [];
  let offset = 0;
  const attributes = rawAttrs.map((a) => { const item = { shaderLocation: a.shaderLocation, offset, format: a.format }; offset += a.size; return item; });
  return [{ arrayStride: offset, stepMode: "vertex", attributes }];
}
