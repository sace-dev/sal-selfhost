#!/usr/bin/env bash
# End-to-end cross-compilation bundle builder for SAL targets.
# Emits target-specific LLVM IR and pure-SAL runtime objects into a reproducible release bundle.
set -euo pipefail
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=0

die() { echo "cross-bundle: $*" >&2; exit 1; }
usage() {
    cat <<'USAGE'
usage: bash packaging/cross/bundle.sh --target TRIPLE [--bin PATH] [--version VER] [--out DIR] [--skip-objects] [--dry-run]
Supported: x86_64-unknown-linux-gnu, aarch64-unknown-linux-gnu, arm64-apple-darwin, x86_64-pc-windows-msvc, wasm32-unknown-unknown
USAGE
}

# Target-specific pure-SAL runtime module lists matching shell/native_runtime.sal::runtimeGroupModules.
runtime_group_modules() {
    local mode=$1 group=$2
    case "$group" in
        abi) echo "slab_abi glue_abi fiber_abi containers_abi fiber_ctx_abi channel_abi scope_abi reactor_abi values_abi slots_abi" ;;
        rt_core) echo "rt_core_arena rt_core_bridges rt_core_counts rt_core_format rt_core_handles rt_core_io rt_core_lifecycle rt_core_own rt_core_reclaim rt_core_release rt_core_share rt_core_slab rt_core_state rt_core_storage rt_core_strings" ;;
        rt_collections) echo "rt_collections_helpers rt_collections_list rt_collections_list_slots rt_collections_map rt_collections_map_index rt_collections_ordered rt_collections_str" ;;
        rt_values) echo "rt_values_dec rt_values_queue" ;;
        rt_os)
            local base="epoch_wake host_interface rt_os_blocking rt_os_chan rt_os_cli_fs rt_os_handles rt_os_net rt_os_net_names rt_os_net_wait rt_os_platform rt_os_process rt_os_process_io rt_os_process_wait rt_os_reactor rt_os_sanitizer rt_os_sched rt_os_scope rt_os_select rt_os_sockets rt_os_stack rt_os_start rt_os_timer rt_os_trim rt_os_worker"
            if [[ $mode == "darwin" ]]; then echo "$base rt_os_poller_kqueue"; else echo "$base rt_os_poller_epoll"; fi
            ;;
        windows) echo "fiber_ctx rt_os_windows rt_os_windows_iocp epoch_wake host_interface" ;;
        freestanding) echo "bump_allocator stack_buffer byte_slice" ;;
        *) die "unknown runtime group: $group" ;;
    esac
}

group_paths() {
    local mode=$1 group=$2 module
    for module in $(runtime_group_modules "$mode" "$group"); do
        printf 'runtime/sal/%s.sal\n' "$module"
    done
}

target="" bin="" version="0.1.0-dev" out_dir="dist/cross" skip_objects=0 dry_run=0
while (($#)); do
    case $1 in
        --target) (($# >= 2)) && [[ -n $2 ]] || die "--target requires a value"; shift; target=$1 ;;
        --bin) (($# >= 2)) && [[ -n $2 ]] || die "--bin requires a value"; shift; bin=$1 ;;
        --version) (($# >= 2)) && [[ -n $2 ]] || die "--version requires a value"; shift; version=$1 ;;
        --out) (($# >= 2)) && [[ -n $2 ]] || die "--out requires a value"; shift; out_dir=$1 ;;
        --skip-objects) skip_objects=1 ;;
        --dry-run) dry_run=1 ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
    shift
done
[[ -n $target ]] || { usage >&2; exit 2; }

platform_label="" obj_ext="o" archive_ext="tar.gz" clang_triple="$target" runtime_mode="posix"
case "$target" in
    x86_64-unknown-linux-gnu) platform_label="linux-x86_64"; runtime_mode="linux" ;;
    aarch64-unknown-linux-gnu) platform_label="linux-arm64"; runtime_mode="linux" ;;
    arm64-apple-darwin) platform_label="macos-arm64"; clang_triple="arm64-apple-macosx14.0.0"; runtime_mode="darwin" ;;
    x86_64-pc-windows-msvc) platform_label="windows-x86_64"; obj_ext="obj"; archive_ext="zip"; runtime_mode="windows" ;;
    wasm32-unknown-unknown) platform_label="wasm32"; runtime_mode="freestanding" ;;
    *) die "unsupported target triple: $target" ;;
esac
bundle_name="sal-${version}-${platform_label}-cross"

if [[ $dry_run -eq 1 ]]; then
    echo "target=${target}"
    echo "clang_triple=${clang_triple}"
    echo "platform=${platform_label}"
    echo "runtime_mode=${runtime_mode}"
    echo "object_ext=.${obj_ext}"
    echo "artifact=${out_dir}/${bundle_name}.${archive_ext}"
    if [[ $runtime_mode == "linux" || $runtime_mode == "darwin" ]]; then
        echo "runtime_core_modules=$(runtime_group_modules "$runtime_mode" rt_core)"
        echo "runtime_collections_modules=$(runtime_group_modules "$runtime_mode" rt_collections)"
        echo "runtime_values_modules=$(runtime_group_modules "$runtime_mode" rt_values)"
        echo "runtime_os_modules=$(runtime_group_modules "$runtime_mode" rt_os)"
    else
        echo "runtime_modules=$(runtime_group_modules "$runtime_mode" "$runtime_mode")"
    fi
    exit 0
fi

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$repo_root"
if [[ -z $bin ]]; then
    if [[ -x build/sal3 ]]; then bin="$repo_root/build/sal3"; else bin=$(command -v sal3 || true); fi
fi
[[ -n $bin && -x $bin ]] || die "sal3 compiler binary not found (pass --bin PATH)"

mkdir -p "$out_dir"
work=$(mktemp -d "${TMPDIR:-/tmp}/sal-cross.XXXXXX")
trap 'rm -rf "$work"' EXIT
stage="$work/$bundle_name"
mkdir -p "$stage/ir" "$stage/obj" "$stage/runtime/sal"

emit_unit() {
    local unit_name=$1; shift
    local ll_path="$stage/ir/${unit_name}.ll"
    "$bin" emit llvm --elide-proved --triple "$clang_triple" "$@" -o "$ll_path"
    if [[ $skip_objects -eq 0 ]] && command -v clang >/dev/null 2>&1; then
        clang --target="$clang_triple" -O2 -x ir -c "$ll_path" -o "$stage/obj/${unit_name}.${obj_ext}"
    fi
}

case "$runtime_mode" in
    windows)
        emit_unit "sal_rt_fiber_ctx_win64" runtime/sal/fiber_ctx.sal
        emit_unit "sal_rt_windows" runtime/sal/rt_os_windows.sal runtime/sal/rt_os_windows_iocp.sal runtime/sal/epoch_wake.sal runtime/sal/host_interface.sal
        cp runtime/sal/fiber_ctx.sal runtime/sal/rt_os_windows.sal runtime/sal/rt_os_windows_iocp.sal runtime/sal/epoch_wake.sal runtime/sal/host_interface.sal "$stage/runtime/sal/"
        ;;
    freestanding)
        emit_unit "sal_rt_freestanding" runtime/sal/bump_allocator.sal runtime/sal/stack_buffer.sal runtime/sal/byte_slice.sal
        cp runtime/sal/bump_allocator.sal runtime/sal/stack_buffer.sal runtime/sal/byte_slice.sal "$stage/runtime/sal/"
        ;;
    linux|darwin)
        for abi in $(runtime_group_modules "$runtime_mode" abi); do
            emit_unit "sal_rt_${abi%_abi}_sal" "runtime/sal/${abi}.sal"
            cp "runtime/sal/${abi}.sal" "$stage/runtime/sal/"
        done
        for group in rt_core rt_collections rt_values rt_os; do
            group_files=()
            while IFS= read -r path; do group_files+=("$path"); done < <(group_paths "$runtime_mode" "$group")
            emit_unit "sal_rt_group_${group#rt_}" "${group_files[@]}"
            cp "${group_files[@]}" "$stage/runtime/sal/"
        done
        ;;
esac

printf '%s\n' "$version" > "$stage/VERSION"
printf '%s\n' "$target" > "$stage/TARGET"
cat > "$stage/README.txt" <<README
SAL Cross-Compilation Runtime Bundle
Version: ${version} | Target: ${target} | Triple: ${clang_triple} | Mode: ${runtime_mode}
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
