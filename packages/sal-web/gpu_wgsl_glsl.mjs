// WGSL / GLSL ES 3.00 shader translator and per-pipeline WebGL2 compiler.
import { extractWgslEntry, mapGlslType, parseWgslStructs, stripWgslComments } from "./gpu_wgsl_parse.mjs";

const PASSTHROUGH_VS = `#version 300 es\nprecision highp float;\nconst vec2 POS[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\nout vec2 v_uv;\nvoid main() { vec2 p = POS[gl_VertexID % 3]; v_uv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }`;
const PASSTHROUGH_FS = `#version 300 es\nprecision highp float;\nout vec4 outColor;\nvoid main() { outColor = vec4(1.0, 1.0, 1.0, 1.0); }`;

function inferGlslType(expr) {
  const t = expr.trim();
  for (const ty of ["vec4", "vec3", "vec2", "ivec4", "ivec3", "ivec2", "uvec4", "uvec3", "uvec2", "mat4", "mat3", "mat2"]) {
    if (t.startsWith(`${ty}(`)) return ty;
  }
  if (/^float\s*\(/.test(t) || /^-?\d+\.\d+/.test(t)) return "float";
  if (/^uint\s*\(/.test(t) || /^\d+u\b/.test(t)) return "uint";
  if (/^int\s*\(/.test(t) || /^-?\d+\b/.test(t)) return "int";
  if (/^(true|false)\b/.test(t)) return "bool";
  return t.match(/^([A-Z][A-Za-z0-9_]*)\s*\(/)?.[1] ?? "vec4";
}

function translateWgslBody(body) {
  let out = body;
  out = out.replace(/\barray\s*<\s*([A-Za-z0-9_<>]+)\s*,\s*(\d+)\s*>\s*\(/g, (_, e, n) => `${mapGlslType(e)}[${n}](`);
  out = out.replace(/\b(vec[234]|mat[234]x[234])\s*<\s*(f32|i32|u32)\s*>/g, (m) => mapGlslType(m));
  out = out.replace(/\b(vec[234][fiu]|mat[234]x[234]f)\b/g, (m) => mapGlslType(m));
  out = out.replace(/\bf32\s*\(/g, "float(").replace(/\bi32\s*\(/g, "int(").replace(/\bu32\s*\(/g, "uint(");
  out = out.replace(/\b(\d+\.\d+|\d+)f\b/g, "$1").replace(/\b(\d+)i\b/g, "$1");
  out = out.replace(/\b(?:var|let|const)\s+([A-Za-z_]\w*)\s*:\s*([A-Za-z0-9_<>]+)\s*=\s*([^;]+);/g, (_, n, ty, rhs) => {
    const arr = rhs.trim().match(/^([A-Za-z_]\w*)\[(\d+)\]\(/);
    return arr ? `${arr[1]} ${n}[${arr[2]}] = ${rhs.trim()};` : `${mapGlslType(ty)} ${n} = ${rhs.trim()};`;
  });
  out = out.replace(/\b(?:var|let|const)\s+([A-Za-z_]\w*)\s*:\s*([A-Za-z0-9_<>]+)\s*;/g, (_, n, ty) => `${mapGlslType(ty)} ${n};`);
  out = out.replace(/\b(?:var|let|const)\s+([A-Za-z_]\w*)\s*=\s*([^;]+);/g, (_, n, rhs) => {
    const arr = rhs.trim().match(/^([A-Za-z_]\w*)\[(\d+)\]\(/);
    return arr ? `${arr[1]} ${n}[${arr[2]}] = ${rhs.trim()};` : `${inferGlslType(rhs)} ${n} = ${rhs.trim()};`;
  });
  return out;
}

const emitStructDef = (name, fields) => `struct ${name} {\n${fields.map((f) => `  ${f.glslType} ${f.name};`).join("\n")}\n};`;
const builtinExpr = (b, ty) => (b === "vertex_index" ? (ty === "int" ? "gl_VertexID" : "uint(gl_VertexID)") : b === "instance_index" ? (ty === "int" ? "gl_InstanceID" : "uint(gl_InstanceID)") : "gl_FragCoord");

function buildStageGlsl(stage, entry, structs) {
  const decls = [], callArgs = [], setup = [], outDecls = [], post = [], usedStructs = new Set();
  const isVs = stage === "vertex";
  for (const p of entry.params) {
    if (p.builtin) { callArgs.push(builtinExpr(p.builtin, p.glslType)); }
    else if (p.location !== null) {
      const sym = isVs ? `_in_loc_${p.location}` : `v_loc_${p.location}`;
      decls.push(isVs ? `layout(location = ${p.location}) in ${p.glslType} ${sym};` : `in ${p.glslType} ${sym};`);
      callArgs.push(sym);
    } else if (structs.has(p.wgslType)) {
      usedStructs.add(p.wgslType);
      setup.push(`  ${p.wgslType} _arg_${p.name};`);
      for (const f of structs.get(p.wgslType)) {
        if (f.builtin) setup.push(`  _arg_${p.name}.${f.name} = ${builtinExpr(f.builtin, f.glslType)};`);
        else if (f.location !== null) {
          const sym = isVs ? `_in_loc_${f.location}` : `v_loc_${f.location}`;
          decls.push(isVs ? `layout(location = ${f.location}) in ${f.glslType} ${sym};` : `in ${f.glslType} ${sym};`);
          setup.push(`  _arg_${p.name}.${f.name} = ${sym};`);
        }
      }
      callArgs.push(`_arg_${p.name}`);
    }
  }
  const fnName = isVs ? "_sal_vs_main" : "_sal_fs_main";
  if (structs.has(entry.retType)) {
    usedStructs.add(entry.retType);
    post.push(`  ${entry.retGlsl} _out = ${fnName}(${callArgs.join(", ")});`);
    if (isVs) {
      for (const f of structs.get(entry.retType)) {
        if (f.builtin === "position") post.push(`  gl_Position = _out.${f.name};`);
        else if (f.location !== null) { outDecls.push(`out ${f.glslType} v_loc_${f.location};`); post.push(`  v_loc_${f.location} = _out.${f.name};`); }
      }
    } else {
      const target = structs.get(entry.retType).find((f) => f.location === 0) ?? structs.get(entry.retType)[0];
      post.push(`  outColor = _out.${target.name};`);
    }
  } else {
    post.push(`  ${isVs ? "gl_Position" : "outColor"} = ${fnName}(${callArgs.join(", ")});`);
  }
  const paramsSig = entry.params.map((p) => `${p.glslType} ${p.name}`).join(", ");
  const structDefs = [...usedStructs].map((name) => emitStructDef(name, structs.get(name))).join("\n");
  return [
    "#version 300 es", "precision highp float;", structDefs, ...decls, ...outDecls, isVs ? "" : "out vec4 outColor;",
    `${entry.retGlsl} ${fnName}(${paramsSig}) {\n${translateWgslBody(entry.body)}\n}`,
    `void main() {\n${[...setup, ...post].join("\n")}\n}`,
  ].filter(Boolean).join("\n");
}

export function translateShaderToGlsl300(source, vsEntry = "vs_main", fsEntry = "fs_main") {
  if (!source || typeof source !== "string") return null;
  if (source.includes("#version 300 es")) {
    const hasPos = source.includes("gl_Position"), hasOut = /\bout\s+vec4\b/.test(source);
    return { vertexGlsl: hasPos ? source : PASSTHROUGH_VS, fragmentGlsl: hasOut && !hasPos ? source : (!hasOut ? PASSTHROUGH_FS : source) };
  }
  const clean = stripWgslComments(source), structs = parseWgslStructs(clean);
  const vs = extractWgslEntry(clean, "vertex", vsEntry), fs = extractWgslEntry(clean, "fragment", fsEntry);
  if (!vs || !fs) return null;
  return { vertexGlsl: buildStageGlsl("vertex", vs, structs), fragmentGlsl: buildStageGlsl("fragment", fs, structs) };
}

export function compileWebGl2Pipeline(gl, source, vsEntry = "vs_main", fsEntry = "fs_main") {
  if (!gl || typeof gl.createShader !== "function" || typeof gl.createProgram !== "function") return null;
  const translated = translateShaderToGlsl300(source, vsEntry, fsEntry);
  if (!translated) return null;
  try {
    const compile = (type, src) => {
      const sh = gl.createShader(type);
      gl.shaderSource(sh, src); gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) { gl.deleteShader(sh); return null; }
      return sh;
    };
    const vs = compile(gl.VERTEX_SHADER, translated.vertexGlsl), fs = compile(gl.FRAGMENT_SHADER, translated.fragmentGlsl);
    if (!vs || !fs) { if (vs) gl.deleteShader(vs); if (fs) gl.deleteShader(fs); return null; }
    const program = gl.createProgram();
    gl.attachShader(program, vs); gl.attachShader(program, fs); gl.linkProgram(program);
    gl.deleteShader(vs); gl.deleteShader(fs);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) { gl.deleteProgram(program); return null; }
    return { program, vertexGlsl: translated.vertexGlsl, fragmentGlsl: translated.fragmentGlsl };
  } catch { return null; }
}
