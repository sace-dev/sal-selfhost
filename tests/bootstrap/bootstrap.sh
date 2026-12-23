#!/usr/bin/env bash
# Stage 0 builds the driver. Stage 1+ emit LLVM; clang only assembles and links.
set -euo pipefail
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=0
cd "$(dirname "$0")/../.."

die() { echo "bootstrap: $*" >&2; exit 1; }
usage() { echo "usage: bash tests/bootstrap/bootstrap.sh [--build-sal1] [--dry-run] [--rung 1|2|3|4|full | --skip-rungs | --from-sal2 BINARY [--skip-rungs]]"; }

rung=full
explicit_rung=false
skip_rungs=false
seed=
dry=false
standalone=false
while (($#)); do
    case $1 in
        --build-sal1) standalone=true ;;
        --dry-run) dry=true ;;
        --from-sal2)
            (($# >= 2)) && [[ -n $2 ]] || { usage >&2; exit 2; }
            shift
            seed=$1
            ;;
        --skip-rungs) skip_rungs=true ;;
        --rung) explicit_rung=true; (($# >= 2)) || { usage >&2; exit 2; }; shift; rung=$1 ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done
case $rung in
    1|2|3|4) ladder=("$rung") ;;
    full) ladder=(1 2 3 4) ;;
    *) usage >&2; exit 2 ;;
esac
if $skip_rungs || [[ -n $seed ]]; then
    if $explicit_rung || $standalone; then
        die "development flags cannot be combined with --rung or --build-sal1"
    fi
    ladder=(4)
    rung=dev
fi

# Each rung includes its dependencies. Keep compiler tests in the source set,
# just like tests/oracle/check_stage1_oracle.py; exclude standalone fixtures.
sources_for() {
    local roots=(kernels) folder listing
    if (($1 >= 2)); then roots+=(types util diag frontend/flat); fi
    if (($1 >= 3)); then roots+=(frontend/flat_check frontend/fmt pkg); fi
    if (($1 >= 4)); then roots+=(ir prove backends runtime shell); fi
    for folder in "${roots[@]}"; do
        [[ -d $folder ]] || die "missing $folder/"
        listing=$(find "$folder" -type f -name '*.sal')
        [[ -n $listing ]] || die "no SAL sources under $folder/"
        printf '%s\n' "$listing"
    done | sort
    case $1 in
        2) echo tests/bootstrap/probe_parse.sal ;;
        3) echo tests/bootstrap/probe_check.sal ;;
    esac
}

if $standalone; then ladder=(4); fi
if $dry; then
    for level in "${ladder[@]}"; do
        echo "=== rung $level ==="
        sources_for "$level"
    done
    exit 0
fi

SAL_BIN="${SAL_BIN:-$(command -v sal || true)}"
if [[ -z $SAL_BIN && -x ${HOME:-}/.local/bin/sal ]]; then
    SAL_BIN="$HOME/.local/bin/sal"
fi
export SAL_BIN
if [[ -z $seed ]]; then
    command -v "$SAL_BIN" >/dev/null || die "cannot find Stage 0 sal: put it on PATH or set SAL_BIN"
else
    [[ -f $seed && -x $seed ]] || die "expected executable sal2: $seed"
fi
command -v clang >/dev/null || die "clang is required"
# Non-interactive build hosts may not source rustup's shell profile.
if ! command -v rustc >/dev/null && [[ -x $HOME/.cargo/bin/rustc ]]; then
    export PATH="$PATH:$HOME/.cargo/bin"
fi
host_os=$(uname -s)
# Ask for the triple Clang writes into IR. On macOS -dumpmachine says darwin
# but modules target macosx, and -Werror rejects the mismatch.
host_triple=$(clang -x c -S -emit-llvm -o - - </dev/null | awk -F'"' '/^target triple =/ { print $2 }')
host_triple=${host_triple:-$(clang -dumpmachine)}
shopt -s nullglob
runtime=(runtime/c_shim/sal_rt_{core,collections,values,os}.c)
bridge=tests/bootstrap/sal1_main.c
auditor=tests/bootstrap/verify_determinism.py

# Do not purge unrelated build products or reuse stale stages on a failed run.
[[ ! -L build ]] || die "refusing symlinked build directory"
mkdir -p build
work=$(mktemp -d build/bootstrap.XXXXXX)
trap 'rm -rf "$work"' EXIT
old_shards=()
if [[ -n $seed ]]; then
    cp "$seed" "$work/seed"
    rm -f build/sal{3,4}{,.o,.ll}
    old_shards=(build/sal{3,4}_shards)
elif ! $standalone; then
    old_shards=(build/sal{2,3}_shards)
    rm -f build/sal{1,2,3}{,.o,.ll} build/rung{1,2,3}{,.o,.ll}
fi
# Bash 3.2 (macOS) rejects a plain expansion of an empty array under set -u.
for folder in ${old_shards[@]+"${old_shards[@]}"}; do
    [[ ! -L $folder ]] || die "refusing symlinked $folder"
    if [[ -d $folder ]]; then
        rm -f "$folder"/shard_*.ll
        rmdir "$folder" || die "unexpected files in $folder"
    fi
done

load_sources() {
    sources_for "$1" > "$work/sources"
    sources=()
    while IFS= read -r path; do
        sources+=("$path")
    done < "$work/sources"
}

build_sal1() {
    # Stage 0's parallel Cranelift path cannot import sinf. Use its LLVM
    # backend without the long optimization passes (30s child-tool limit).
    local fast_codegen="+-O0 +-Xclang +-disable-llvm-passes"
    local system_libs=(-lpthread -lm -ldl)
    local bridge_flags=(-std=c11 -Wall -Wextra -Werror -O2 -nostdlib -r)
    if [[ $host_os == Darwin ]]; then
        # ld64 localizes the bridge symbols itself, so objcopy is not needed.
        bridge_flags+=("-Wl,-unexported_symbol,_sal_rt_*")
        # GlobalISel, the arm64 default at -O0, nearly exhausts the 30s limit.
        fast_codegen+=" +-fno-global-isel"
    else
        command -v objcopy >/dev/null || die "Stage 0 requires objcopy"
        system_libs=(-lutil -lrt "${system_libs[@]}")
    fi
    SAL_CLANG="$(command -v clang)" CCC_OVERRIDE_OPTIONS="$fast_codegen" \
        "$SAL_BIN" build --target native --release --entry nativeCliMain \
        "${sources[@]}" -o "$work/sal1.o"
    [[ -f $work/libsal_rt.a ]] || die "Stage 0 did not produce libsal_rt.a"

    # Only the bridge uses C shim handles. Keep its sal_rt_* definitions
    # local so compiled Stage 0 code uses its own runtime (including Own).
    clang "${bridge_flags[@]}" "$bridge" "${runtime[@]}" -o "$work/bridge.o"
    if [[ $host_os != Darwin ]]; then
        objcopy --wildcard --localize-symbol='sal_rt_*' "$work/bridge.o"
    fi
    clang -O2 "$work/sal1.o" "$work/bridge.o" "$work/libsal_rt.a" \
        "${system_libs[@]}" -o "$work/sal1"
    mv "$work/sal1" "$1"
    echo "Built $1"
}

link_stage() {
    local folder=$1
    # Stable basenames keep stage and scratch paths out of ThinLTO module IDs.
    printf '%s\n' "$folder"/*.ll "$bridge" "${runtime[@]}" | xargs -P "$jobs" -n 1 bash -c '
        case $3 in
            *.ll) clang ${1:+"$1"} -Wall -Wextra -Werror -O2 -x ir -c - -o "${3%.ll}.o" < "$3" ;;
            *.c)  name=${3##*/}
                  clang ${1:+"$1"} -Wall -Wextra -Werror -O2 -std=c11 -pthread -DSAL_SELFHOST -c "$3" -o "$2/${name%.c}.o" ;;
        esac
    ' _ "$lto" "$folder"
    (cd "$folder" && clang ${lto:+"$lto"} ${linker:+"$linker"} -O2 -pthread *.o -lm -o compiler)
}

emit_object() {
    echo "$1 -> build/$2.ll"
    "$1" emit llvm --triple "$host_triple" "${sources[@]}" > "$work/module.ll"
    python3 "$auditor" --check-ll "$work/module.ll"
    mv "$work/module.ll" "build/$2.ll"
    clang -Wall -Wextra -Werror -O2 -x ir -c - -o "build/$2.o" < "build/$2.ll"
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

build_stage() {
    local compiler=$1 stage=$2 folder="$work/$2"
    local TIMEFORMAT="$2 clang + link: %3R seconds"
    mkdir "$folder"
    echo "$compiler -> build/$stage ($shards LLVM modules)"
    if ((shards == 1)); then
        "$compiler" emit llvm --triple "$host_triple" "${sources[@]}" > "$folder/shard_0000.ll"
    else
        "$compiler" emit llvm --shards "$shards" --triple "$host_triple" "${sources[@]}" | split_shards "$folder"
    fi
    printf '%s\n' "$folder"/*.ll | xargs -P "$jobs" -n 1 python3 "$auditor" --check-ll
    time link_stage "$folder"
    mv "$folder/compiler" "build/$stage"
    if ((shards == 1)); then
        mv "$folder/shard_0000.ll" "build/$stage.ll"
        mv "$folder/shard_0000.o" "build/$stage.o"
    else
        rm "$folder"/*.o
        mv "$folder" "build/${stage}_shards"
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

load_sources 4
if $standalone; then
    build_sal1 "${SAL1_OUT:-build/sal1}"
    exit 0
fi
# Probe a real link. A compiler accepting -flto may lack a linker plugin.
lto=
linker=
jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN || echo 1)
shards=${SAL_LLVM_SHARDS:-64}
[[ $shards =~ ^[1-9][0-9]*$ ]] || die "SAL_LLVM_SHARDS must be a positive integer"
if [[ ${ladder[0]} == 4 || $rung == full ]]; then
    for candidate in -fuse-ld=lld ""; do
        for mode in -flto=thin -flto; do
            if clang -Werror "$mode" ${candidate:+"$candidate"} -x c - -o "$work/probe" \
                <<< 'int main(void) { return 0; }' >/dev/null 2>&1; then
                lto=$mode
                linker=$candidate
                break 2
            fi
        done
    done
    echo "Bootstrap optimization: -O2 ${lto:-without LTO} $linker"
fi

if [[ -n $seed ]]; then
    compiler="$work/seed"
    # A seed may accept --shards while still emitting module-wide register
    # numbers and the old literal table. Only compare current-format stages.
    printf 'function marker() returns String effects [alloc]\ndo\n  let inlineMarker = "format"\n  if stringLength(inlineMarker) == 0\n    return inlineMarker\n  end\n  return "bootstrap_format"\nend\n' > "$work/marker.sal"
    "$compiler" emit llvm --triple "$host_triple" "$work/marker.sal" > "$work/marker.ll"
    if ! grep -qF '@.sal_blk_' "$work/marker.ll" || grep -qF 'c"\66\6f\72\6d\61\74\00"' "$work/marker.ll"; then
        echo "Building temporary compiler for the current LLVM format"
        "$compiler" emit llvm --triple "$host_triple" "${sources[@]}" > "$work/upgrade.ll"
        python3 "$auditor" --check-ll "$work/upgrade.ll"
        clang -O0 -x ir -c "$work/upgrade.ll" -o "$work/upgrade.o"
        compiler="$work/upgrade"
        legacy=()
        if grep -q '^@sal_literal_blocks =' "$work/upgrade.ll"; then legacy=(-DSAL_LEGACY_LITERALS); fi
        clang ${legacy[@]+"${legacy[@]}"} ${linker:+"$linker"} -std=c11 -Wall -Wextra -Werror -O2 -pthread -DSAL_SELFHOST \
            "$bridge" "$work/upgrade.o" "${runtime[@]}" -lm -o "$compiler"
    fi
    build_stage "$compiler" sal3
    build_stage ./build/sal3 sal4
    compare_stages sal3 sal4
    exit 0
fi
build_sal1 build/sal1
for level in "${ladder[@]}"; do
    load_sources "$level"
    if ((level < 4)); then
        emit_object ./build/sal1 "rung$level"
        bash tests/bootstrap/probe_rung.sh "$level"
    else
        build_stage ./build/sal1 sal2
    fi
done
if [[ $rung == full || $rung == dev ]]; then
    build_stage ./build/sal2 sal3
    compare_stages sal2 sal3
    if [[ $rung == dev ]]; then exit 0; fi
    SAL2=./build/sal2
    # A match result starts as an empty slot, not a live list to drop.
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
  let items: List<Int> = listNew()
  listPush(items, 42)
  let selected = selectNumbers(Numbers(items))
  return listGet(selected, 0) - 42
end
SAL
    "$SAL2" emit llvm --triple "$host_triple" --entry listMatchProbe "$work/list_match.sal" -o "$work/list_match.ll"
    clang -std=c11 -Wall -Wextra -Werror -O2 "$work/list_match.ll" "${runtime[@]}" -lm -o "$work/list_match"
    "$work/list_match" || die "LLVM match result lost its list or trapped"
    echo "LLVM -O2 list match probe passed"
    bash tests/oracle/run_oracle.sh --mode run --compiler "$SAL2" --baseline sal0 --diff
fi
