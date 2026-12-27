#!/usr/bin/env python3
"""Live Apple Silicon Metal 3 GPU vs CPU GPU-VM + simdgroup_matrix GEMM parity runner."""
import json, os, platform, shutil, subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAL = os.environ.get("SAL_BIN") or shutil.which("sal3") or shutil.which("sal") or "sal3"
CLANG = "/usr/bin/clang" if os.path.exists("/usr/bin/clang") else (shutil.which("clang") or "clang")


def run(cmd, cwd=None):
    proc = subprocess.run(cmd, cwd=cwd, text=True, capture_output=True)
    if proc.returncode != 0:
        raise RuntimeError(f"command failed ({proc.returncode}): {' '.join(cmd)}\n{proc.stdout}\n{proc.stderr}")
    return proc.stdout


def extract_block(text, begin_marker, end_marker):
    start = text.index(begin_marker) + len(begin_marker)
    return text[start:text.index(end_marker, start)].strip()


def collect_oracle_sources():
    files = []
    for folder in ("types", "kernels", "util", "diag", "frontend", "ir", "backends/devices", "backends/vm"):
        files.extend(str(p) for p in sorted((ROOT / folder).rglob("*.sal")) if not p.name.endswith(("_tests.sal", "_test.sal")))
    for path in sorted((ROOT / "pkg").glob("*.sal")):
        if not path.name.endswith("_tests.sal") and (
            path.name.startswith(("resolve", "manifest", "json_")) or path.name in ("semver.sal", "unicode_print.sal")
        ):
            files.append(str(path))
    for rel in ("runtime/abi.sal", "backends/caps.sal", "stdlib/gpu/types.sal",
                "stdlib/gpu/layout.sal", "tests/gpu_hardware/emit_and_vm_oracle.sal"):
        files.append(str(ROOT / rel))
    return files


def build_sal_runtime_object(work_dir):
    stub = work_dir / "rt_stub.sal"
    stub.write_text("function main() returns Int\ndo\n  return 0\nend\n", encoding="utf-8")
    cache_dir = work_dir / "rt_cache"
    run([SAL, "build", "--cache-dir", str(cache_dir), str(stub), "-o", str(work_dir / "rt_stub_bin")])
    objs = sorted((cache_dir / "obj").glob("runtime-*-sal.o"))
    if not objs:
        raise RuntimeError("could not locate SAL runtime object in build cache")
    return objs[0]


def write_emitted_shaders_c(work_dir, shaders):
    entries = ", ".join(json.dumps(source) for source in shaders)
    c_path = work_dir / "emitted_shaders.c"
    c_path.write_text(
        "#include <stdint.h>\n#include <string.h>\n"
        f"static const char *const kShaders[{len(shaders)}] = {{{entries}}};\n"
        f"int64_t sal_parity_shader_length(int64_t slot) {{ return (slot >= 0 && slot < {len(shaders)}) ? (int64_t)strlen(kShaders[slot]) : 0; }}\n"
        f"int64_t sal_parity_shader_byte(int64_t slot, int64_t idx) {{ if (slot < 0 || slot >= {len(shaders)}) return 0; size_t n = strlen(kShaders[slot]); return (idx >= 0 && (size_t)idx < n) ? (int64_t)(uint8_t)kShaders[slot][idx] : 0; }}\n",
        encoding="utf-8",
    )
    obj_path = work_dir / "emitted_shaders.o"
    run([CLANG, "-O2", "-Wall", "-Wextra", "-Werror", "-c", str(c_path), "-o", str(obj_path)])
    return obj_path


def main():
    if platform.system() != "Darwin":
        print("SKIP run_metal_parity.py: requires macOS Apple Silicon Metal 3 hardware")
        return 0
    with tempfile.TemporaryDirectory(prefix="sal_metal_parity_") as td:
        work = Path(td)
        oracle_bin = work / "emit_and_vm_oracle"
        run([SAL, "build", "--cache-dir", str(work / "oracle_cache"), *collect_oracle_sources(),
             "--entry", "tests::gpu_hardware::emit_and_vm_oracle::main", "-o", str(oracle_bin)])
        oracle_out = run([str(oracle_bin)])
        vm_bits = " ".join(extract_block(oracle_out, "===BEGIN_GPU_VM_BITS===", "===END_GPU_VM_BITS===").split())
        vec_msl = extract_block(oracle_out, "===BEGIN_VECTOR_ADD_MSL===", "===END_VECTOR_ADD_MSL===")
        copy_msl = extract_block(oracle_out, "===BEGIN_COPY_SECOND_MSL===", "===END_COPY_SECOND_MSL===")
        grid2d_msl = extract_block(oracle_out, "===BEGIN_GRID_2D_MSL===", "===END_GRID_2D_MSL===")
        assert "kernel void sal_ns_4demo9vectorAdd" in vec_msl, "unexpected emitted vectorAdd MSL"
        assert "kernel void sal_ns_4demo10copySecond" in copy_msl, "unexpected emitted copySecond MSL"
        assert "kernel void sal_ns_4demo11writeGrid2D" in grid2d_msl, "unexpected emitted writeGrid2D MSL"
        shaders_obj = write_emitted_shaders_c(work, [vec_msl, copy_msl, grid2d_msl])
        bridge_obj = work / "metal_bridge.o"
        run([CLANG, "-fobjc-arc", "-O2", "-Wall", "-Wextra", "-Werror", "-c",
             str(ROOT / "stdlib/gpu/metal/metal_bridge.m"), "-o", str(bridge_obj)])
        live_ll, live_obj, live_bin = work / "live.ll", work / "live.o", work / "live_bin"
        live_sources = [
            "kernels/utf8.sal", "util/text.sal", "backends/devices/msl_mesh_coopmat.sal",
            "stdlib/gpu/types.sal", "stdlib/gpu/layout.sal", "stdlib/gpu/metal/types.sal",
            "stdlib/gpu/metal/ffi.sal", "stdlib/gpu/metal/driver.sal", "stdlib/gpu/metal/live.sal",
            "stdlib/tensor/tensor.sal", "stdlib/tensor/ops.sal", "tests/gpu_hardware/metal_live_parity.sal",
        ]
        run([SAL, "emit", "llvm", "--triple", "arm64-apple-darwin", *[str(ROOT / p) for p in live_sources],
             "--entry", "tests::gpu_hardware::metal_live_parity::main", "-o", str(live_ll)])
        run([CLANG, "-O2", "-Wno-override-module", "-c", str(live_ll), "-o", str(live_obj)])
        rt_obj = build_sal_runtime_object(work)
        run([CLANG, "-O2", str(live_obj), str(bridge_obj), str(shaders_obj), str(rt_obj),
             "-framework", "Metal", "-framework", "Foundation", "-lm", "-o", str(live_bin)])
        live_out = run([str(live_bin)])
        print(live_out.strip())
        metal_bits = next((l.split("=", 1)[1].strip() for l in live_out.splitlines()
                           if l.startswith("METAL_VECTOR_ADD_BITS=")), "")
        if metal_bits != vm_bits:
            raise AssertionError(f"GPU vs CPU GPU-VM bit mismatch!\nGPU: {metal_bits}\nVM : {vm_bits}")
        for required in ("METAL_COPY_SECOND=PASS", "METAL_GRID_2D_MATCHED=16/16",
                         "METAL_sal_simdgroup_gemm_f32_MATCHED=256/256",
                         "METAL_sal_simdgroup_gemm_f16_MATCHED=256/256", "METAL_LIVE_PARITY=PASS"):
            if required not in live_out:
                raise AssertionError(f"missing expected live hardware check: {required}")
        print("PASS Metal 3 live hardware parity: 64/64 vectorAdd + copySecond + 2D bounds + 256/256 FP32/FP16 GEMM")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
