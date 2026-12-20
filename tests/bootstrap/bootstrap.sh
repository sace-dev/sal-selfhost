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
    if (($1 >= 2)); then roots+=(types util diag frontend/lexer frontend/parser); fi
    if (($1 >= 3)); then roots+=(frontend/check pkg); fi
    if (($1 >= 4)); then roots+=(ir backends runtime shell); fi
    for folder in "${roots[@]}"; do
        [[ -d $folder ]] || die "missing $folder/"
        listing=$(find "$folder" -type f -name '*.sal')
        [[ -n $listing ]] || die "no SAL sources under $folder/"
        printf '%s\n' "$listing"
    done | sort
}

if $standalone; then ladder=(4); fi
if $dry; then
    for level in "${ladder[@]}"; do
        echo "=== rung $level ==="
        sources_for "$level"
    done
    exit 0
fi

export SAL_BIN="${SAL_BIN:-$(command -v sal || echo /home/admin/.local/bin/sal)}"
if [[ -z $seed ]]; then
    command -v "$SAL_BIN" >/dev/null || die "cannot find Stage 0: $SAL_BIN"
else
    [[ -f $seed && -x $seed ]] || die "expected executable sal2: $seed"
fi
command -v clang >/dev/null || die "clang is required"
# Non-interactive build hosts may not source rustup's shell profile.
if ! command -v rustc >/dev/null && [[ -x $HOME/.cargo/bin/rustc ]]; then
    export PATH="$PATH:$HOME/.cargo/bin"
fi
host_triple=$(clang -dumpmachine)
shopt -s nullglob
runtime=(runtime/c_shim/sal_rt_{core,collections,values,os}.c)
bridge=tests/bootstrap/sal1_main.c
auditor=tests/bootstrap/verify_determinism.py

# Do not purge unrelated build products or reuse stale stages on a failed run.
[[ ! -L build ]] || die "refusing symlinked build directory"
mkdir -p build
work=$(mktemp -d build/bootstrap.XXXXXX)
trap 'rm -rf "$work"' EXIT
if [[ -n $seed ]]; then
    cp "$seed" "$work/seed"
    rm -f build/sal{3,4}{,.o,.ll}
elif ! $standalone; then
    rm -f build/sal{1,2,3}{,.o,.ll} build/rung{1,2,3}{,.o,.ll} build/probe{2,3}.o
fi

load_sources() {
    sources_for "$1" > "$work/sources"
    sources=()
    while IFS= read -r path; do
        sources+=("$path")
    done < "$work/sources"
}

build_sal1() {
    command -v objcopy >/dev/null || die "Stage 0 requires objcopy"
    # Stage 0's parallel Cranelift path cannot import sinf. Use its LLVM
    # backend without the long optimization passes (30s child-tool limit).
    SAL_CLANG="$(command -v clang)" CCC_OVERRIDE_OPTIONS="+-O0 +-Xclang +-disable-llvm-passes" \
        "$SAL_BIN" build --target native --release --entry nativeCliMain \
        "${sources[@]}" -o "$work/sal1.o"
    [[ -f $work/libsal_rt.a ]] || die "Stage 0 did not produce libsal_rt.a"

    # Only the bridge uses C shim handles. Keep its sal_rt_* definitions
    # local so compiled Stage 0 code uses its own runtime (including Own).
    clang -std=c11 -Wall -Wextra -Werror -O2 -nostdlib -r "$bridge" "${runtime[@]}" -o "$work/bridge.o"
    objcopy --wildcard --localize-symbol='sal_rt_*' "$work/bridge.o"
    clang -O2 "$work/sal1.o" "$work/bridge.o" "$work/libsal_rt.a" \
        -lutil -lrt -lpthread -lm -ldl -o "$work/sal1"
    mv "$work/sal1" "$1"
    echo "Built $1"
}

link_stage() {
    clang ${lto:+"$lto"} ${linker:+"$linker"} -std=c11 -Wall -Wextra -Werror -O2 -DSAL_SELFHOST "$bridge" "build/$1.o" "${runtime[@]}" -lm -o "build/$1"
}

emit_object() {
    echo "$1 -> build/$2.ll"
    "$1" emit llvm --triple "$host_triple" "${sources[@]}" > "$work/module.ll"
    python3 "$auditor" --check-ll "$work/module.ll"
    mv "$work/module.ll" "build/$2.ll"
    # A common stdin module name avoids embedding the stage number in objects.
    local flags=
    case $2 in sal*) flags=$lto ;; esac
    clang ${flags:+"$flags"} -Wall -Wextra -Werror -O2 -x ir -c - -o "build/$2.o" < "build/$2.ll"
}

load_sources 4
if $standalone; then
    build_sal1 "${SAL1_OUT:-build/sal1}"
    exit 0
fi
# Probe a real link. A compiler accepting -flto may lack a linker plugin.
lto=
linker=
if [[ ${ladder[0]} == 4 || $rung == full ]]; then
    for candidate in "" -fuse-ld=lld; do
        if clang -Werror -flto ${candidate:+"$candidate"} -x c - -o "$work/probe" \
            <<< 'int main(void) { return 0; }' >/dev/null 2>&1; then
            lto=-flto
            linker=$candidate
            break
        fi
    done
    echo "Bootstrap optimization: -O2 ${lto:-without LTO} $linker"
fi

if [[ -n $seed ]]; then
    emit_object "$work/seed" sal3
    link_stage sal3
    emit_object ./build/sal3 sal4
    link_stage sal4
    python3 "$auditor" --compare build/sal3.ll build/sal4.ll
    python3 "$auditor" --compare build/sal3 build/sal4
    exit 0
fi
build_sal1 build/sal1
for level in "${ladder[@]}"; do
    load_sources "$level"
    if ((level < 4)); then
        emit_object ./build/sal1 "rung$level"
        bash tests/bootstrap/probe_rung.sh "$level"
    else
        emit_object ./build/sal1 sal2
        link_stage sal2
    fi
done
if [[ $rung == full || $rung == dev ]]; then
    emit_object ./build/sal2 sal3
    link_stage sal3
    python3 "$auditor" --compare build/sal2.ll build/sal3.ll
    python3 "$auditor" --compare build/sal2 build/sal3
    if command -v sha256sum >/dev/null; then
        sha256sum build/sal{2,3}{.ll,}
    else
        shasum -a 256 build/sal{2,3}{.ll,}
    fi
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
    bash tests/oracle/run_oracle.sh --mode run --compiler "$SAL2" --diff
fi
