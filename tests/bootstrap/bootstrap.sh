#!/usr/bin/env bash
# A sal3 compiles this tree to build/sal3, and that to an identical build/sal4.
# The compilers emit LLVM; clang only assembles and links. Zero C runtime files.
set -euo pipefail
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=0
cd "$(dirname "$0")/../.."

die() { echo "bootstrap: $*" >&2; exit 1; }
usage() {
    cat <<'EOF'
usage: bash tests/bootstrap/bootstrap.sh [--seed SEED] [--obj-cache DIR] [--fast-stage1] [--skip-rungs] [--dry-run]
  --seed SEED       the sal3 seed to start from (default: $SAL3_SEED, then sal3 on
                    PATH, then ~/.local/bin/sal3; --from-sal2 is kept as a legacy alias)
  --skip-rungs      stop at the fixed point, without the probe and the oracle
  --dry-run         list the sources and stop
EOF
}

seed=${SAL3_SEED:-}
obj_cache=${SAL_OBJ_CACHE_DIR:-}
skip_rungs=false
fast_stage1=false
dry=false
while (($#)); do
    case $1 in
        --dry-run) dry=true ;;
        --fast-stage1) fast_stage1=true ;;
        --obj-cache)
            (($# >= 2)) && [[ -n $2 ]] || { usage >&2; exit 2; }
            shift
            obj_cache=$1
            ;;
        --seed|--from-sal2)
            (($# >= 2)) && [[ -n $2 ]] || { usage >&2; exit 2; }
            shift
            seed=$1
            ;;
        --skip-rungs) skip_rungs=true ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done

# Keep compiler tests in the source set, just like
# tests/oracle/check_stage1_oracle.py; exclude standalone fixtures,
# runtime/sal/ (self-hosted runtime library, not part of the compiler),
# and stdlib test suites (*_tests.sal).
list_sources() {
    local folder listing
    {
        for folder in kernels types util diag frontend/flat{,_check} frontend/fmt pkg ir prove backends bindgen lsp docgen repl runtime shell; do
            [[ -d $folder ]] || die "missing $folder/"
            listing=$(find "$folder" -path 'runtime/sal' -prune -o -type f -name '*.sal' -print)
            [[ -n $listing ]] || die "no SAL sources under $folder/"
            printf '%s\n' "$listing"
        done
        for folder in stdlib/args stdlib/toml stdlib/compress stdlib/archive stdlib/path packages/sal-web packages/sal-mobile; do
            [[ -d $folder ]] || die "missing $folder/"
            listing=$(find "$folder" -type f -name '*.sal' ! -name '*_tests.sal' -print)
            [[ -n $listing ]] || die "no SAL sources under $folder/"
            printf '%s\n' "$listing"
        done
    } | sort
}
if $dry; then
    list_sources
    exit 0
fi

seed=${seed:-$(command -v sal3 || true)}
if [[ -z $seed && -x ${HOME:-}/.local/bin/sal3 ]]; then
    seed="$HOME/.local/bin/sal3"
fi
[[ -n $seed ]] || die "needs a sal3 to start from: install one (docs/INSTALL.md), or pass --seed or set SAL3_SEED"
[[ -f $seed && -x $seed ]] || die "expected an executable sal3: $seed"
seed=$(cd "$(dirname "$seed")" && pwd)/$(basename "$seed")
command -v clang >/dev/null || die "clang is required"
$skip_rungs || python3 -c 'import sys; sys.exit(sys.version_info < (3, 10))' ||
    die "the oracle needs Python 3.10 or later: put it on PATH as python3, or pass --skip-rungs"
# Ask for the triple Clang writes into IR. On macOS -dumpmachine says darwin
# but modules target macosx, and -Werror rejects the mismatch.
host_triple=$(clang -x c -S -emit-llvm -o - - </dev/null | awk -F'"' '/^target triple =/ { print $2 }')
host_triple=${host_triple:-$(clang -dumpmachine)}
abi_modules=(slab glue fiber containers fiber_ctx channel scope reactor values slots)
rt_groups=(core collections values os)
bridge=tests/bootstrap/sal1_main.c
auditor=tests/bootstrap/verify_determinism.py

# Do not purge unrelated build products or reuse stale stages on a failed run.
[[ ! -L build ]] || die "refusing symlinked build directory"
mkdir -p build
work=$(mktemp -d build/bootstrap.XXXXXX)
trap 'rm -rf "$work"' EXIT
# A released sal3 is a launcher that finds the compiler beside itself, so run
# the seed where it is, unless this build replaces it.
if [[ $seed -ef build/sal3 || $seed -ef build/sal4 ]]; then
    cp "$seed" "$work/seed"
    seed="$work/seed"
fi

list_rt_os_sources() {
    local f
    for f in runtime/sal/rt_os_*.sal; do
        [[ $f == *_tests.sal ]] && continue
        if [[ $host_triple == *windows* || $host_triple == *mingw* || $host_triple == *msvc* ]]; then
            [[ $f == *poller_epoll.sal || $f == *poller_kqueue.sal ]] && continue
        elif [[ $host_triple == *apple* || $host_triple == *darwin* ]]; then
            [[ $f == *poller_epoll.sal || $f == *rt_os_windows*.sal ]] && continue
        else
            [[ $f == *poller_kqueue.sal || $f == *rt_os_windows*.sal ]] && continue
        fi
        printf '%s\n' "$f"
    done | sort
}

# Compatibility patch only when bootstrapping from an older seed that predates
# native `@sal_rt_cell_mask` and weak `sal_literals` section bounds.
patch_seed_rt_core() {
    local ll=$1
    if grep -q '@sal_glob_runtime_3a_3asal_3a_3art_5fcore_5fstate_3a_3asal_5frt_5fcell_5fmask' "$ll"; then
        python3 - "$ll" "$host_triple" <<'PY'
import sys
path, triple = sys.argv[1], sys.argv[2]
text = open(path, encoding="utf-8").read()
text = text.replace(
    "@sal_glob_runtime_3a_3asal_3a_3art_5fcore_5fstate_3a_3asal_5frt_5fcell_5fmask",
    "@sal_rt_cell_mask",
)
if "apple" in triple or "darwin" in triple:
    text = text.replace(
        "declare i64 @__start_sal_literals()",
        'declare extern_weak i64 @"\\01section$start$__DATA_CONST$__sal_literals"()',
    ).replace(
        "declare i64 @__stop_sal_literals()",
        'declare extern_weak i64 @"\\01section$end$__DATA_CONST$__sal_literals"()',
    ).replace(
        "@__start_sal_literals",
        '@"\\01section$start$__DATA_CONST$__sal_literals"',
    ).replace(
        "@__stop_sal_literals",
        '@"\\01section$end$__DATA_CONST$__sal_literals"',
    )
else:
    text = text.replace(
        "declare i64 @__start_sal_literals()",
        "declare extern_weak i64 @__start_sal_literals()",
    ).replace(
        "declare i64 @__stop_sal_literals()",
        "declare extern_weak i64 @__stop_sal_literals()",
    )
open(path, "w", encoding="utf-8").write(text)
PY
    fi
}

emit_pure_sal_runtime() {
    local compiler=$1 outdir=$2 slab_switches abi os_files=() pids=() pid
    slab_switches=$(read_slab_switches "$compiler")
    for abi in "${abi_modules[@]}"; do
        "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" \
            "runtime/sal/${abi}_abi.sal" -o "$outdir/sal_rt_${abi}_sal.ll" &
        pids+=("$!")
    done
    "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" \
        runtime/sal/rt_core_*.sal -o "$outdir/sal_rt_group_core.ll" &
    pids+=("$!")
    "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" \
        runtime/sal/rt_collections_*.sal -o "$outdir/sal_rt_group_collections.ll" &
    pids+=("$!")
    "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" \
        runtime/sal/rt_values_dec.sal runtime/sal/rt_values_queue.sal -o "$outdir/sal_rt_group_values.ll" &
    pids+=("$!")
    while IFS= read -r f; do
        os_files+=("$f")
    done < <(list_rt_os_sources)
    "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" \
        "${os_files[@]}" -o "$outdir/sal_rt_group_os.ll" &
    pids+=("$!")
    for pid in "${pids[@]}"; do
        wait "$pid"
    done
    for abi in "${abi_modules[@]}"; do
        check_slab_ll "$outdir/sal_rt_${abi}_sal.ll"
    done
    patch_seed_rt_core "$outdir/sal_rt_group_core.ll"
}
clear_stage() {
    local folder="build/${1}_shards" abi grp
    rm -f "build/$1"{,.o,.ll}
    [[ ! -L $folder ]] || die "refusing symlinked $folder"
    if [[ -d $folder ]]; then
        rm -f "$folder"/shard_*.ll
        for abi in "${abi_modules[@]}"; do
            rm -f "$folder/sal_rt_${abi}_sal.ll"
        done
        for grp in "${rt_groups[@]}"; do
            rm -f "$folder/sal_rt_group_${grp}.ll"
        done
        rm -f "$folder/sal_rt_host_sal.ll"
        rmdir "$folder" || die "unexpected files in $folder"
    fi
}

link_stage() {
    local folder=$1 opt_flag=${2:--O2} stage_lto=${3-$lto} used_dir=""
    if [[ -n $obj_cache ]]; then
        used_dir="$work/used_${folder##*/}"; rm -rf "$used_dir"; mkdir -p "$obj_cache" "$used_dir"
    fi
    # Stable basenames keep stage and scratch paths out of ThinLTO module IDs.
    printf '%s\n' "$folder"/*.ll "$bridge" | xargs -P "$jobs" -n 1 bash -c '
        set -euo pipefail
        stage_lto=$1 opt_flag=$2 folder=$3 obj_cache=$4 used_dir=$5 meta=$6 hash_cmd=$7 target=$8
        case $target in
            *.ll)
                out=${target%.ll}.o
                if [[ -n $obj_cache ]]; then
                    file_hash=$($hash_cmd < "$target" | awk "{print \$1}")
                    key=$(printf "%s\n%s\n" "$meta" "$file_hash" | $hash_cmd | awk "{print \$1}")
                    [[ -n $file_hash && -n $key ]] || exit 1
                    cached="$obj_cache/$key.o"
                    : > "$used_dir/$key"
                    if [[ -f $cached ]]; then
                        cp "$cached" "$out"
                        exit 0
                    fi
                    clang ${stage_lto:+"$stage_lto"} -Wall -Wextra -Werror "$opt_flag" -x ir -c - -o "$out" < "$target"
                    tmp="$obj_cache/$key.tmp.$$"
                    cp "$out" "$tmp" && mv -f "$tmp" "$cached"
                else
                    clang ${stage_lto:+"$stage_lto"} -Wall -Wextra -Werror "$opt_flag" -x ir -c - -o "$out" < "$target"
                fi
                ;;
            *.c)
                name=${target##*/}
                clang ${stage_lto:+"$stage_lto"} -Wall -Wextra -Werror "$opt_flag" -std=c11 -pthread -DSAL_SELFHOST -c "$target" -o "$folder/${name%.c}.o"
                ;;
        esac
    ' _ "$stage_lto" "$opt_flag" "$folder" "$obj_cache" "$used_dir" \
        "${clang_ver}|${host_triple}|${opt_flag}|${stage_lto}" "$hash_tool"
    local lto_cache=()
    [[ $stage_lto == -flto=thin && ${#thinlto_cache[@]} -gt 0 ]] && lto_cache=("${thinlto_cache[@]}")
    (cd "$folder" && clang ${stage_lto:+"$stage_lto"} ${linker:+"$linker"} "${lto_cache[@]+"${lto_cache[@]}"}" "$opt_flag" -pthread ./*.o -lm -o compiler)
}
split_shards() {
    awk -v count="$shards" -v folder="$1" '
        /^; === SAL_LLVM_SHARD / {
            if ($0 != "; === SAL_LLVM_SHARD " seen+0 "/" count " ===") exit 1
            if (seen && (!lines || close(file))) exit 1
            lines = 0
            file = sprintf("%s/shard_%04d.ll", folder, seen++)
            next
        }
        !seen { exit 1 }
        { print > file; lines++ }
        END { if (!lines || seen != count || close(file)) exit 1 }
    '
}

# The LTO link inlines the runtime, so the compiler's own list reads stay calls into it. A seed that
# lacks the switch builds without it, and what it builds is then not the last generation.
read_switches() {
    if [[ -n $lto ]] && { [[ $1 == ./build/* ]] ||
        "$1" emit llvm --runtime-calls --triple "$host_triple" "$work/marker.sal" >/dev/null 2>&1; }; then
        echo --runtime-calls
    fi
}

can_emit_slab() {
    local sw abi
    sw=$(read_slab_switches "$1")
    for abi in "${abi_modules[@]}"; do
        "$1" emit llvm ${sw:+"$sw"} --triple "$host_triple" "runtime/sal/${abi}_abi.sal" -o "$work/probe_${abi}_cap.ll" >/dev/null 2>&1 || return 1
        ! grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$work/probe_${abi}_cap.ll" || return 1
    done
}

check_slab_ll() {
    if grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$1"; then
        die "$1 must contain 0 @sal_rt_has_arith_error and 0 @sal_rt_set_trap references"
    fi
}

read_slab_switches() {
    if "$1" emit llvm --elide-proved --triple "$host_triple" runtime/sal/slab_abi.sal >/dev/null 2>&1; then
        echo --elide-proved
    fi
}

build_stage() {
    local compiler=$1 stage=$2 opt_flag=${3:--O2} stage_lto=${4-$lto} folder="$work/$2" switches slab_switches
    switches=$(read_switches "$1")
    local TIMEFORMAT="$2 clang + link: %3R seconds"
    rm -rf "$folder"
    mkdir "$folder"
    echo "$compiler -> build/$stage ($shards LLVM modules, $opt_flag ${stage_lto:-no-lto})"
    if ((shards == 1)); then
        "$compiler" emit llvm ${switches:+"$switches"} --triple "$host_triple" "${sources[@]}" > "$folder/shard_0000.ll"
    else
        "$compiler" emit llvm ${switches:+"$switches"} --shards "$shards" --triple "$host_triple" "${sources[@]}" | split_shards "$folder"
    fi
    emit_pure_sal_runtime "$compiler" "$folder"
    slab_switches=$(read_slab_switches "$compiler")
    "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" \
        runtime/sal/rt_host_*.sal -o "$folder/sal_rt_host_sal.ll"
    printf '%s\n' "$folder"/*.ll | xargs -P "$jobs" -n 1 python3 "$auditor" --check-ll
    time link_stage "$folder" "$opt_flag" "$stage_lto"
    mv "$folder/compiler" "build/$stage"
    if ((shards == 1)); then
        mv "$folder/shard_0000.ll" "build/$stage.ll"
        mv "$folder/shard_0000.o" "build/$stage.o"
    else
        rm "$folder"/*.o
        mv "$folder" "build/${stage}_shards"
    fi
}
same_modules() {
    if ((shards == 1)); then
        cmp -s "build/$1.ll" "build/$2.ll"
    else
        diff -rq "build/${1}_shards" "build/${2}_shards" >/dev/null
    fi
}

compare_stages() {
    local left
    if ((shards == 1)); then
        cmp "build/$1.ll" "build/$2.ll"
    else
        for left in "build/${1}_shards"/*.ll; do
            cmp "$left" "build/${2}_shards/${left##*/}"
        done
    fi
    python3 "$auditor" --compare "build/$1" "build/$2"
}

# A match result starts as an empty slot, not a live list to drop.
probe_list_match() {
    cat > "$work/list_match.sal" <<'SAL'
choice Payload
  Numbers(items: List<Int>)
  Empty
end

function selectNumbers(payload: Payload) returns List<Int> effects [alloc]
do
  return match payload
    case Numbers(items)
      items
    case Empty
      listNew()
  end
end

function listMatchProbe() returns Int effects [alloc]
do
  var items: List<Int> = listNew()
  listPush(edit items, 42)
  let selected = selectNumbers(Numbers(items))
  return listGet(selected, 0) - 42
end
SAL
    local probe_dir="$work/probe_rt"
    mkdir -p "$probe_dir"
    "$1" emit llvm --triple "$host_triple" --entry listMatchProbe "$work/list_match.sal" -o "$probe_dir/list_match.ll"
    emit_pure_sal_runtime "$1" "$probe_dir"
    local ll
    for ll in "$probe_dir"/*.ll; do
        clang -O2 -x ir -c "$ll" -o "${ll%.ll}.o"
    done
    clang -O2 -pthread "$probe_dir"/*.o -lm -o "$probe_dir/list_match"
    "$probe_dir/list_match" || die "LLVM match result lost its list or trapped"
    echo "LLVM -O2 list match probe passed (100% pure-SAL runtime)"
}

clear_stage sal3; clear_stage sal4
list_sources > "$work/sources"
sources=(); while IFS= read -r path; do sources+=("$path"); done < "$work/sources"

# Probe a real link. A compiler accepting -flto may lack a linker plugin.
lto=; linker=; thinlto_cache=()
jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN || echo 1)
shards=${SAL_LLVM_SHARDS:-64}
[[ $shards =~ ^[1-9][0-9]*$ ]] || die "SAL_LLVM_SHARDS must be a positive integer"
for candidate in -fuse-ld=lld ""; do
    for mode in -flto=thin -flto; do
        if clang -Werror "$mode" ${candidate:+"$candidate"} -x c - -o "$work/probe" <<< 'int main(void) { return 0; }' >/dev/null 2>&1; then
            lto=$mode; linker=$candidate; break 2
        fi
    done
done
if [[ -z $linker ]] && clang -Werror -fuse-ld=lld -x c - -o "$work/probe" <<< "int main(void) { return 0; }" >/dev/null 2>&1; then
    linker=-fuse-ld=lld
fi
clang_ver=$(clang --version | head -n 1)
hash_tool="shasum -a 256"; command -v sha256sum >/dev/null 2>&1 && hash_tool=sha256sum
if [[ -n $obj_cache ]]; then
    obj_cache=$(mkdir -p "$obj_cache" && cd "$obj_cache" && pwd)
    thinlto_policy="prune_interval=0s:cache_size_bytes=200m:prune_after=1h"
    if [[ $lto == -flto=thin && $linker == -fuse-ld=lld ]] && \
        clang -Werror -flto=thin -fuse-ld=lld -Wl,--thinlto-cache-dir="$work/thinlto_probe" -Wl,--thinlto-cache-policy="$thinlto_policy" \
            -x c - -o "$work/probe" <<< "int main(void) { return 0; }" >/dev/null 2>&1; then
        mkdir -p "$obj_cache/thinlto"
        thinlto_cache=(-Wl,--thinlto-cache-dir="$obj_cache/thinlto" -Wl,--thinlto-cache-policy="$thinlto_policy")
    fi
fi
echo "Bootstrap optimization: -O2 ${lto:-without LTO} $linker${obj_cache:+ (obj-cache: $obj_cache)}${thinlto_cache:+ (thinlto-cache)}"

compiler=$seed
can_emit_slab "$compiler" || die "Seed cannot emit all pure-SAL runtime ABIs (${abi_modules[*]}); C fallback was removed. Use a current sal3 binary."
if $fast_stage1; then
    clear_stage sal2; build_stage "$compiler" sal2 -O1 ""; compiler=./build/sal2
fi
build_stage "$compiler" sal3
$fast_stage1 && clear_stage sal2
build_stage ./build/sal3 sal4
# The seed may be older than the code generator in this tree. Then only sal4 is
# what this tree makes of itself, so it takes the place of sal3.
if ! same_modules sal3 sal4; then
    echo "The seed generates other code than this tree: building one more generation"
    clear_stage sal3
    for suffix in "" .o .ll _shards; do [[ -e build/sal4$suffix ]] && mv "build/sal4$suffix" "build/sal3$suffix"; done
    build_stage ./build/sal3 sal4
fi
compare_stages sal3 sal4
if [[ -n $obj_cache && "${SAL_OBJ_CACHE_PRUNE:-0}" == "1" && -d "$work/used_sal4" ]]; then
    rm -f "$obj_cache"/*.tmp.*
    for cached_obj in "$obj_cache"/*.o; do
        [[ -e $cached_obj ]] || continue
        stem=${cached_obj##*/}
        [[ -e "$work/used_sal4/${stem%.o}" ]] || rm -f "$cached_obj"
    done
fi
if $skip_rungs; then exit 0; fi
probe_list_match ./build/sal3
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal3
