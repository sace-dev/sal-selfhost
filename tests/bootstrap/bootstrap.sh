#!/usr/bin/env bash
# A sal3 compiles this tree to build/sal3, and that to an identical build/sal4.
# The compilers emit LLVM; clang only assembles and links.
set -euo pipefail
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=0
cd "$(dirname "$0")/../.."

die() { echo "bootstrap: $*" >&2; exit 1; }
usage() {
    cat <<'EOF'
usage: bash tests/bootstrap/bootstrap.sh [--from-sal2 SEED] [--skip-rungs] [--dry-run]
  --from-sal2 SEED  the sal3 to start from (default: $SAL3_SEED, then sal3 on
                    PATH, then ~/.local/bin/sal3)
  --skip-rungs      stop at the fixed point, without the probe and the oracle
  --dry-run         list the sources and stop
EOF
}

seed=${SAL3_SEED:-}
skip_rungs=false
dry=false
while (($#)); do
    case $1 in
        --dry-run) dry=true ;;
        --from-sal2)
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
# tests/oracle/check_stage1_oracle.py; exclude standalone fixtures and
# runtime/sal/ (self-hosted runtime library, not part of the compiler).
list_sources() {
    local folder listing
    for folder in kernels types util diag frontend/flat{,_check} frontend/fmt pkg ir prove backends bindgen runtime shell; do
        [[ -d $folder ]] || die "missing $folder/"
        listing=$(find "$folder" -path 'runtime/sal' -prune -o -type f -name '*.sal' -print)
        [[ -n $listing ]] || die "no SAL sources under $folder/"
        printf '%s\n' "$listing"
    done | sort
}
if $dry; then
    list_sources
    exit 0
fi

seed=${seed:-$(command -v sal3 || true)}
if [[ -z $seed && -x ${HOME:-}/.local/bin/sal3 ]]; then
    seed="$HOME/.local/bin/sal3"
fi
[[ -n $seed ]] || die "needs a sal3 to start from: install one (docs/INSTALL.md), or pass --from-sal2 or set SAL3_SEED"
[[ -f $seed && -x $seed ]] || die "expected an executable sal3: $seed"
seed=$(cd "$(dirname "$seed")" && pwd)/$(basename "$seed")
command -v clang >/dev/null || die "clang is required"
$skip_rungs || python3 -c 'import sys; sys.exit(sys.version_info < (3, 10))' ||
    die "the oracle needs Python 3.10 or later: put it on PATH as python3, or pass --skip-rungs"
# Ask for the triple Clang writes into IR. On macOS -dumpmachine says darwin
# but modules target macosx, and -Werror rejects the mismatch.
host_triple=$(clang -x c -S -emit-llvm -o - - </dev/null | awk -F'"' '/^target triple =/ { print $2 }')
host_triple=${host_triple:-$(clang -dumpmachine)}
runtime=(runtime/c_shim/sal_rt_{core,collections,values,os}.c)
slab_sal=(runtime/sal/slab_abi.sal)
glue_sal=(runtime/sal/glue_abi.sal)
fiber_sal=(runtime/sal/fiber_abi.sal)
containers_sal=(runtime/sal/containers_abi.sal)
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

clear_stage() {
    local folder="build/${1}_shards"
    rm -f "build/$1"{,.o,.ll}
    [[ ! -L $folder ]] || die "refusing symlinked $folder"
    if [[ -d $folder ]]; then
        rm -f "$folder"/shard_*.ll "$folder"/sal_rt_slab_sal.ll "$folder"/sal_rt_glue_sal.ll "$folder"/sal_rt_fiber_sal.ll "$folder"/sal_rt_containers_sal.ll
        rmdir "$folder" || die "unexpected files in $folder"
    fi
}

link_stage() {
    local folder=$1 use_slab=${2:-true} use_glue=${3:-true} use_fiber=${4:-true} use_containers=${5:-true} extra_flags=""
    if $use_slab; then extra_flags="$extra_flags -DSAL_RT_SLAB_SAL"; fi
    if $use_glue; then extra_flags="$extra_flags -DSAL_RT_GLUE_SAL"; fi
    if $use_fiber; then extra_flags="$extra_flags -DSAL_RT_FIBER_SAL"; fi
    if $use_containers; then extra_flags="$extra_flags -DSAL_RT_CONTAINERS_SAL"; fi
    # Stable basenames keep stage and scratch paths out of ThinLTO module IDs.
    printf '%s\n' "$folder"/*.ll "$bridge" "${runtime[@]}" | xargs -P "$jobs" -n 1 bash -c '
        case $4 in
            *.ll) clang ${1:+"$1"} -Wall -Wextra -Werror -O2 -x ir -c - -o "${4%.ll}.o" < "$4" ;;
            *.c)  name=${4##*/}
                  clang ${1:+"$1"} -Wall -Wextra -Werror -O2 -std=c11 -pthread -DSAL_SELFHOST $3 -c "$4" -o "$2/${name%.c}.o" ;;
        esac
    ' _ "$lto" "$folder" "$extra_flags"
    (cd "$folder" && clang ${lto:+"$lto"} ${linker:+"$linker"} -O2 -pthread ./*.o -lm -o compiler)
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
    local sw
    sw=$(read_slab_switches "$1")
    "$1" emit llvm ${sw:+"$sw"} --triple "$host_triple" "${slab_sal[@]}" -o "$work/probe_slab_cap.ll" >/dev/null 2>&1 &&
        "$1" emit llvm ${sw:+"$sw"} --triple "$host_triple" "${glue_sal[@]}" -o "$work/probe_glue_cap.ll" >/dev/null 2>&1 &&
        "$1" emit llvm ${sw:+"$sw"} --triple "$host_triple" "${fiber_sal[@]}" -o "$work/probe_fiber_cap.ll" >/dev/null 2>&1 &&
        "$1" emit llvm ${sw:+"$sw"} --triple "$host_triple" "${containers_sal[@]}" -o "$work/probe_containers_cap.ll" >/dev/null 2>&1 &&
        ! grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$work/probe_slab_cap.ll" &&
        ! grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$work/probe_glue_cap.ll" &&
        ! grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$work/probe_fiber_cap.ll" &&
        ! grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$work/probe_containers_cap.ll"
}

check_slab_ll() {
    if grep -qE 'call .*@(sal_rt_has_arith_error|sal_rt_set_trap)' "$1"; then
        die "$1 must contain 0 @sal_rt_has_arith_error and 0 @sal_rt_set_trap references"
    fi
}

read_slab_switches() {
    if "$1" emit llvm --elide-proved --triple "$host_triple" "${slab_sal[@]}" >/dev/null 2>&1; then
        echo --elide-proved
    fi
}

build_stage() {
    local compiler=$1 stage=$2 use_slab=${3:-true} use_glue=${4:-true} use_fiber=${5:-true} use_containers=${6:-true} folder="$work/$2" switches slab_switches
    switches=$(read_switches "$1")
    local TIMEFORMAT="$2 clang + link: %3R seconds"
    rm -rf "$folder"
    mkdir "$folder"
    echo "$compiler -> build/$stage ($shards LLVM modules)"
    if ((shards == 1)); then
        "$compiler" emit llvm ${switches:+"$switches"} --triple "$host_triple" "${sources[@]}" > "$folder/shard_0000.ll"
    else
        "$compiler" emit llvm ${switches:+"$switches"} --shards "$shards" --triple "$host_triple" "${sources[@]}" | split_shards "$folder"
    fi
    if $use_slab; then
        slab_switches=$(read_slab_switches "$1")
        "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" "${slab_sal[@]}" -o "$folder/sal_rt_slab_sal.ll"
        check_slab_ll "$folder/sal_rt_slab_sal.ll"
    fi
    if $use_glue; then
        slab_switches=$(read_slab_switches "$1")
        "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" "${glue_sal[@]}" -o "$folder/sal_rt_glue_sal.ll"
        check_slab_ll "$folder/sal_rt_glue_sal.ll"
    fi
    if $use_fiber; then
        slab_switches=$(read_slab_switches "$1")
        "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" "${fiber_sal[@]}" -o "$folder/sal_rt_fiber_sal.ll"
        check_slab_ll "$folder/sal_rt_fiber_sal.ll"
    fi
    if $use_containers; then
        slab_switches=$(read_slab_switches "$1")
        "$compiler" emit llvm ${slab_switches:+"$slab_switches"} --triple "$host_triple" "${containers_sal[@]}" -o "$folder/sal_rt_containers_sal.ll"
        check_slab_ll "$folder/sal_rt_containers_sal.ll"
    fi
    printf '%s\n' "$folder"/*.ll | xargs -P "$jobs" -n 1 python3 "$auditor" --check-ll
    time link_stage "$folder" "$use_slab" "$use_glue" "$use_fiber" "$use_containers"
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
  let items: List<Int> = listNew()
  listPush(items, 42)
  let selected = selectNumbers(Numbers(items))
  return listGet(selected, 0) - 42
end
SAL
    "$1" emit llvm --triple "$host_triple" --entry listMatchProbe "$work/list_match.sal" -o "$work/list_match.ll"
    local probe_elide
    probe_elide=$(read_slab_switches "$1")
    "$1" emit llvm ${probe_elide:+"$probe_elide"} --triple "$host_triple" "${slab_sal[@]}" -o "$work/probe_slab.ll"
    check_slab_ll "$work/probe_slab.ll"
    clang -O2 -x ir -c "$work/probe_slab.ll" -o "$work/probe_slab.o"
    "$1" emit llvm ${probe_elide:+"$probe_elide"} --triple "$host_triple" "${glue_sal[@]}" -o "$work/probe_glue.ll"
    check_slab_ll "$work/probe_glue.ll"
    clang -O2 -x ir -c "$work/probe_glue.ll" -o "$work/probe_glue.o"
    "$1" emit llvm ${probe_elide:+"$probe_elide"} --triple "$host_triple" "${fiber_sal[@]}" -o "$work/probe_fiber.ll"
    check_slab_ll "$work/probe_fiber.ll"
    clang -O2 -x ir -c "$work/probe_fiber.ll" -o "$work/probe_fiber.o"
    "$1" emit llvm ${probe_elide:+"$probe_elide"} --triple "$host_triple" "${containers_sal[@]}" -o "$work/probe_containers.ll"
    check_slab_ll "$work/probe_containers.ll"
    clang -O2 -x ir -c "$work/probe_containers.ll" -o "$work/probe_containers.o"
    clang -std=c11 -Wall -Wextra -Werror -O2 -DSAL_RT_SLAB_SAL -DSAL_RT_GLUE_SAL -DSAL_RT_FIBER_SAL -DSAL_RT_CONTAINERS_SAL "$work/list_match.ll" "${runtime[@]}" "$work/probe_slab.o" "$work/probe_glue.o" "$work/probe_fiber.o" "$work/probe_containers.o" -lm -o "$work/list_match"
    "$work/list_match" || die "LLVM match result lost its list or trapped"
    echo "LLVM -O2 list match probe passed"
}

clear_stage sal3
clear_stage sal4
list_sources > "$work/sources"
sources=()
while IFS= read -r path; do
    sources+=("$path")
done < "$work/sources"

# Probe a real link. A compiler accepting -flto may lack a linker plugin.
lto=
linker=
jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN || echo 1)
shards=${SAL_LLVM_SHARDS:-64}
[[ $shards =~ ^[1-9][0-9]*$ ]] || die "SAL_LLVM_SHARDS must be a positive integer"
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

compiler=$seed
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
if ! can_emit_slab "$compiler"; then
    echo "Seed cannot emit pure-SAL slab/glue/fiber/containers: building Stage-1 (build/sal1) with C fallback"
    clear_stage sal1
    build_stage "$compiler" sal1 false false false false
    compiler=./build/sal1
    can_emit_slab "$compiler" || die "Stage-1 compiler failed to emit ${slab_sal[*]} / ${glue_sal[*]} / ${fiber_sal[*]} / ${containers_sal[*]}"
fi
build_stage "$compiler" sal3 true true true true
build_stage ./build/sal3 sal4 true true true true
# The seed may be older than the code generator in this tree. Then only sal4 is
# what this tree makes of itself, so it takes the place of sal3.
if ! same_modules sal3 sal4; then
    echo "The seed generates other code than this tree: building one more generation"
    clear_stage sal3
    for suffix in "" .o .ll _shards; do
        if [[ -e build/sal4$suffix ]]; then mv "build/sal4$suffix" "build/sal3$suffix"; fi
    done
    build_stage ./build/sal3 sal4
fi
compare_stages sal3 sal4
if $skip_rungs; then exit 0; fi
probe_list_match ./build/sal3
bash tests/oracle/run_oracle.sh --mode run --compiler ./build/sal3
