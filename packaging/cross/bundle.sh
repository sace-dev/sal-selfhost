#!/usr/bin/env bash
# End-to-end cross-compilation bundle builder for SAL targets.
# Emits target-specific LLVM IR and pure-SAL runtime objects (plus optional COFF/ELF/Mach-O/WASM
# objects when Clang is available) into a reproducible release bundle with SHA-256 checksums.
set -euo pipefail
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=0

die() { echo "cross-bundle: $*" >&2; exit 1; }

usage() {
    cat <<'USAGE'
usage: bash packaging/cross/bundle.sh --target TRIPLE [options]

Supported targets:
  x86_64-unknown-linux-gnu
  aarch64-unknown-linux-gnu
  arm64-apple-darwin
  x86_64-pc-windows-msvc
  wasm32-unknown-unknown

Options:
  --target TRIPLE   Required target triple from the list above
  --bin PATH        Path to sal3 compiler binary (default: build/sal3 or sal3 on PATH)
  --version VER     Bundle version string (default: 0.1.0-dev)
  --out DIR         Output directory for bundles (default: dist/cross)
  --skip-objects    Emit LLVM IR only; do not invoke clang to assemble target objects
  --dry-run         Print target plan and exit without compiling
  -h, --help        Show this help message
USAGE
}

target=""
bin=""
version="0.1.0-dev"
out_dir="dist/cross"
skip_objects=0
dry_run=0

while (($#)); do
    case $1 in
        --target)
            (($# >= 2)) && [[ -n $2 ]] || die "--target requires a value"
            shift
            target=$1
            ;;
        --bin)
            (($# >= 2)) && [[ -n $2 ]] || die "--bin requires a value"
            shift
            bin=$1
            ;;
        --version)
            (($# >= 2)) && [[ -n $2 ]] || die "--version requires a value"
            shift
            version=$1
            ;;
        --out)
            (($# >= 2)) && [[ -n $2 ]] || die "--out requires a value"
            shift
            out_dir=$1
            ;;
        --skip-objects) skip_objects=1 ;;
        --dry-run) dry_run=1 ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
    shift
done

[[ -n $target ]] || { usage >&2; exit 2; }

platform_label=""
obj_ext="o"
archive_ext="tar.gz"
clang_triple="$target"
runtime_mode="posix"

case "$target" in
    x86_64-unknown-linux-gnu)
        platform_label="linux-x86_64"
        runtime_mode="linux"
        ;;
    aarch64-unknown-linux-gnu)
        platform_label="linux-arm64"
        runtime_mode="linux"
        ;;
    arm64-apple-darwin)
        platform_label="macos-arm64"
        clang_triple="arm64-apple-macosx14.0.0"
        runtime_mode="darwin"
        ;;
    x86_64-pc-windows-msvc)
        platform_label="windows-x86_64"
        obj_ext="obj"
        archive_ext="zip"
        runtime_mode="windows"
        ;;
    wasm32-unknown-unknown)
        platform_label="wasm32"
        runtime_mode="freestanding"
        ;;
    *)
        die "unsupported target triple: $target"
        ;;
esac

bundle_name="sal-${version}-${platform_label}-cross"

if [[ $dry_run -eq 1 ]]; then
    echo "target=${target}"
    echo "clang_triple=${clang_triple}"
    echo "platform=${platform_label}"
    echo "runtime_mode=${runtime_mode}"
    echo "object_ext=.${obj_ext}"
    echo "artifact=${out_dir}/${bundle_name}.${archive_ext}"
    exit 0
fi

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$repo_root"

if [[ -z $bin ]]; then
    if [[ -x build/sal3 ]]; then
        bin="$repo_root/build/sal3"
    else
        bin=$(command -v sal3 || true)
    fi
fi
[[ -n $bin && -x $bin ]] || die "sal3 compiler binary not found (pass --bin PATH)"

mkdir -p "$out_dir"
work=$(mktemp -d "${TMPDIR:-/tmp}/sal-cross.XXXXXX")
trap 'rm -rf "$work"' EXIT

stage="$work/$bundle_name"
mkdir -p "$stage/ir" "$stage/obj" "$stage/runtime/sal"

emit_unit() {
    local unit_name=$1
    shift
    local ll_path="$stage/ir/${unit_name}.ll"
    "$bin" emit llvm --elide-proved --triple "$clang_triple" "$@" -o "$ll_path"
    if [[ $skip_objects -eq 0 ]] && command -v clang >/dev/null 2>&1; then
        clang --target="$clang_triple" -O2 -x ir -c "$ll_path" -o "$stage/obj/${unit_name}.${obj_ext}"
    fi
}

case "$runtime_mode" in
    windows)
        emit_unit "sal_rt_fiber_ctx_win64" runtime/sal/fiber_ctx.sal
        emit_unit "sal_rt_windows" runtime/sal/rt_os_windows.sal runtime/sal/rt_os_windows_iocp.sal
        cp runtime/sal/fiber_ctx.sal runtime/sal/rt_os_windows.sal runtime/sal/rt_os_windows_iocp.sal "$stage/runtime/sal/"
        ;;
    freestanding)
        emit_unit "sal_rt_freestanding" runtime/sal/bump_allocator.sal runtime/sal/stack_buffer.sal runtime/sal/byte_slice.sal
        cp runtime/sal/bump_allocator.sal runtime/sal/stack_buffer.sal runtime/sal/byte_slice.sal "$stage/runtime/sal/"
        ;;
    linux|darwin)
        for abi in slab glue fiber containers fiber_ctx channel scope reactor values slots; do
            emit_unit "sal_rt_${abi}_sal" "runtime/sal/${abi}_abi.sal"
            cp "runtime/sal/${abi}_abi.sal" "$stage/runtime/sal/"
        done
        emit_unit "sal_rt_group_core" runtime/sal/rt_core_*.sal
        emit_unit "sal_rt_group_collections" runtime/sal/rt_collections_*.sal
        emit_unit "sal_rt_group_values" runtime/sal/rt_values_dec.sal runtime/sal/rt_values_queue.sal
        os_files=()
        for f in runtime/sal/rt_os_*.sal; do
            if [[ $runtime_mode == "darwin" ]]; then
                [[ $f == *poller_epoll.sal ]] && continue
            else
                [[ $f == *poller_kqueue.sal ]] && continue
            fi
            os_files+=("$f")
        done
        emit_unit "sal_rt_group_os" "${os_files[@]}"
        ;;
esac

printf '%s\n' "$version" > "$stage/VERSION"
printf '%s\n' "$target" > "$stage/TARGET"
cat > "$stage/README.txt" <<README
SAL Cross-Compilation Runtime Bundle
Version: ${version}
Target:  ${target}
Triple:  ${clang_triple}
Mode:    ${runtime_mode}

Contents:
  ir/           Target LLVM IR modules (.ll)
  obj/          Assembled target objects (.${obj_ext}), when clang was available
  runtime/sal/  Pure-SAL runtime sources for this target
README

artifact="$out_dir/${bundle_name}.${archive_ext}"
if [[ $archive_ext == "zip" ]] && command -v zip >/dev/null 2>&1; then
    (cd "$work" && zip -q -r "$repo_root/$artifact" "$bundle_name")
else
    artifact="$out_dir/${bundle_name}.tar.gz"
    tar -C "$work" -czf "$artifact" "$bundle_name"
fi

if command -v sha256sum >/dev/null 2>&1; then
    (cd "$(dirname "$artifact")" && sha256sum "$(basename "$artifact")" > "$(basename "$artifact").sha256")
else
    (cd "$(dirname "$artifact")" && shasum -a 256 "$(basename "$artifact")" > "$(basename "$artifact").sha256")
fi

echo "wrote $artifact"
