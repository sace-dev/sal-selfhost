#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
export LC_ALL=C

acquire_cache_lock() {
  local lockdir="$cache/build.lock.d" reclaim="$cache/build.lock.reclaim" owner empty_ticks=0
  if command -v flock >/dev/null 2>&1; then
    exec 9>"$cache/build.lock"
    flock 9
    return 0
  fi
  while true; do
    if mkdir "$reclaim" 2>/dev/null; then
      if mkdir "$lockdir" 2>/dev/null; then
        printf '%s\n' "$$" > "$lockdir/pid.tmp" && mv -f "$lockdir/pid.tmp" "$lockdir/pid"
        rmdir "$reclaim" 2>/dev/null || true
        return 0
      fi
      owner=$(cat "$lockdir/pid" 2>/dev/null || true)
      if { [[ -n $owner ]] && ! kill -0 "$owner" 2>/dev/null; } || { [[ -z $owner ]] && ((empty_ticks >= 30)); }; then
        rm -rf "$lockdir" && mkdir "$lockdir" && printf '%s\n' "$$" > "$lockdir/pid.tmp" && mv -f "$lockdir/pid.tmp" "$lockdir/pid"
        rmdir "$reclaim" 2>/dev/null || true
        return 0
      fi
      [[ -n $owner ]] && empty_ticks=0 || empty_ticks=$((empty_ticks + 1))
      rmdir "$reclaim" 2>/dev/null || true
    elif [[ -d $reclaim ]] && find "$reclaim" -maxdepth 0 -mmin +1 2>/dev/null | grep -q .; then
      rmdir "$reclaim" 2>/dev/null || true
    fi
    sleep 0.1
  done
}

release_cache_lock() {
  if command -v flock >/dev/null 2>&1; then return 0; fi
  local lockdir="$cache/build.lock.d" reclaim="$cache/build.lock.reclaim" attempt=0
  while ! mkdir "$reclaim" 2>/dev/null; do
    attempt=$((attempt + 1)); ((attempt >= 50)) && return 0
    sleep 0.05
  done
  if [[ $(cat "$lockdir/pid" 2>/dev/null || true) == "$$" ]]; then
    rm -rf "$lockdir"
  fi
  rmdir "$reclaim" 2>/dev/null || true
}

save_source_snapshots() {
  local copies="$cache/sources" idx=0 path h
  mkdir -p "$copies"
  : > "$work/sources.sha256"
  for path in "${sources[@]}"; do
    h=$($hash_tool < "$path" | awk '{print $1}')
    printf '%s\t%s\t%s\n' "$idx" "$path" "$h" >> "$work/sources.sha256"
    if [[ ! -f "$copies/$idx" ]] || ! cmp -s "$path" "$copies/$idx"; then
      cp "$path" "$work/src.tmp" && mv -f "$work/src.tmp" "$copies/$idx"
    fi
    idx=$((idx + 1))
  done
  mv -f "$work/sources.sha256" "$cache/sources.sha256"
}

extract_ir_slice() {
  local ll=$1 symbol=$2 out_prefix=$3 out_body=$4 out_suffix=$5
  awk -v marker="define i64 @sal_fn_${symbol}() " -v p="$out_prefix" -v b="$out_body" -v s="$out_suffix" '
    BEGIN { state = 0; found = 0 }
    state == 0 && index($0, marker) == 1 { state = 1; found = 1; print > b; next }
    state == 0 { print > p; next }
    state == 1 { print > b; if ($0 == "}") state = 2; next }
    { print > s }
    END { if (!found || state != 2) exit 1 }
  ' "$ll"
}

try_dev_shard_delta() {
  [[ $mode == dev && -f "$cache/sources.sha256" && -f "$cache/emission.sha256" ]] || return 1
  local prev_emit_key prev_comp cur_path prev_idx prev_hash cur_hash diff_count=0 diff_idx=-1 diff_path=""
  read -r prev_emit_key < "$cache/emission.sha256" || return 1
  [[ -n $prev_emit_key ]] && "$units_bin" --validate-stamp "$cache" "$prev_emit_key" || return 1
  prev_comp=$(cat "$cache/compiler.sha256" 2>/dev/null || true)
  [[ -n $prev_comp && $prev_comp == "$comp_hash" ]] || return 1
  local line_idx=0
  while IFS=$'\t' read -r prev_idx cur_path prev_hash; do
    if ((line_idx >= ${#sources[@]})) || [[ ${sources[$line_idx]} != "$cur_path" ]]; then return 1; fi
    cur_hash=$($hash_tool < "$cur_path" | awk '{print $1}')
    if [[ $cur_hash != "$prev_hash" ]]; then
      diff_count=$((diff_count + 1)); diff_idx=$prev_idx; diff_path=$cur_path
    fi
    line_idx=$((line_idx + 1))
  done < "$cache/sources.sha256"
  ((line_idx == ${#sources[@]} && diff_count == 1)) || return 1
  local orig="$cache/sources/$diff_idx"
  [[ -f $orig ]] || return 1
  local plan="$work/delta.plan"
  "$compiler" emit shard-delta "$orig" "$diff_path" > "$plan" 2>/dev/null || return 1
  [[ -s $plan ]] || return 1
  local shard_num symbol
  read -r shard_num symbol < "$plan"
  [[ $shard_num =~ ^[0-9]+$ && $shard_num -lt 64 && -n $symbol ]] || return 1
  local name; name=$(printf 'shard_%04d' "$shard_num")
  local saved="$shards/$name.ll"
  [[ -f $saved ]] || return 1
  mkdir -p "$work/before" "$work/after"
  awk 'NR > 1 { if ($0 == "---") { after = 1; next } if (!after) print > b; else print > a }' \
    b="$work/before/return.sal" a="$work/after/return.sal" "$plan"
  [[ -s "$work/before/return.sal" && -s "$work/after/return.sal" ]] || return 1
  "$compiler" emit llvm --triple "$triple" --shards 64 --out-dir "$work/before" --only-shard "$shard_num" "$work/before/return.sal" >/dev/null 2>&1 || return 1
  "$compiler" emit llvm --triple "$triple" --shards 64 --out-dir "$work/after" --only-shard "$shard_num" "$work/after/return.sal" >/dev/null 2>&1 || return 1
  extract_ir_slice "$work/before/$name.ll" "$symbol" "$work/b.pre" "$work/b.body" "$work/b.suf" || return 1
  extract_ir_slice "$work/after/$name.ll" "$symbol" "$work/a.pre" "$work/a.body" "$work/a.suf" || return 1
  cmp -s "$work/b.pre" "$work/a.pre" && cmp -s "$work/b.suf" "$work/a.suf" || return 1
  awk -v bfile="$work/b.body" -v afile="$work/a.body" -v out="$work/$name.ll" '
    BEGIN {
      RS = "\0"; getline before < bfile; close(bfile); getline after < afile; close(afile)
      getline content < ARGV[1]; close(ARGV[1])
      pos = index(content, before)
      if (pos == 0) exit 1
      rest = substr(content, pos + length(before))
      if (index(rest, before) != 0) exit 1
      printf "%s%s%s", substr(content, 1, pos - 1), after, rest > out
      exit 0
    }' "$saved" || return 1
  mv -f "$work/$name.ll" "$saved"
  return 0
}

write_emission_manifest() {
  local emit_key=$1 idx name src h
  {
    printf '%s\n' "$emit_key"
    for idx in $(seq -w 0 63); do
      name="shard_00$idx"; src="$shards/$name.ll"
      [[ -s $src ]] || { echo "incremental_build: missing $src" >&2; exit 1; }
      $hash_tool < "$src" | awk '{print $1}'
    done
  } > "$work/emission.sha256"
  mv -f "$work/emission.sha256" "$cache/emission.sha256"
}

emit_shards_if_stale() {
  local emit_key=$1 idx name src
  if "$units_bin" --validate-stamp "$cache" "$emit_key"; then return 0; fi
  if try_dev_shard_delta; then
    write_emission_manifest "$emit_key"
    return 0
  fi
  "$compiler" emit llvm "${switches[@]+"${switches[@]}"}" --triple "$triple" --shards 64 \
    --out-dir "$work/emit" "${sources[@]}"
  for idx in $(seq -w 0 63); do
    name="shard_00$idx"; src="$work/emit/$name.ll"
    [[ -s $src ]] || { echo "incremental_build: missing $src" >&2; exit 1; }
    if [[ ! -f "$shards/$name.ll" ]] || ! cmp -s "$src" "$shards/$name.ll"; then
      mv -f "$src" "$shards/$name.ll"
    fi
  done
  write_emission_manifest "$emit_key"
}

compile_ir() {
  local flags_str=$1 marker_dir=$2
  shift 2
  printf '%s\n' "$@" | xargs -P "$jobs" -n 1 bash -c '
    set -euo pipefail
    flags_str=$1 meta=$2 hash_cmd=$3 marker_dir=$4 ll=$5
    obj="${ll%.ll}.o"; keyfile="${ll%.ll}.okey"
    in_hash=$($hash_cmd < "$ll" | awk "{print \$1}")
    key=$(printf "%s\n%s\n" "$meta" "$in_hash" | $hash_cmd | awk "{print \$1}")
    if [[ -f $obj && -f $keyfile ]]; then
      read -r saved_key saved_obj < "$keyfile" || true
      if [[ $saved_key == "$key" && -n ${saved_obj:-} ]]; then
        actual_obj=$($hash_cmd < "$obj" | awk "{print \$1}")
        if [[ $actual_obj == "$saved_obj" ]]; then exit 0; fi
      fi
    fi
    # shellcheck disable=SC2086
    clang $flags_str -x ir -c "$ll" -o "$obj.tmp.$$"
    mv -f "$obj.tmp.$$" "$obj"
    obj_hash=$($hash_cmd < "$obj" | awk "{print \$1}")
    printf "%s %s\n" "$key" "$obj_hash" > "$keyfile.tmp.$$"
    mv -f "$keyfile.tmp.$$" "$keyfile"
    : > "$marker_dir/${ll##*/}"
  ' _ "$flags_str" "${clang_ver}|${triple}|${flags_str}" "$hash_tool" "$marker_dir"
}

run_incremental_build() {
  mode=release
  while (($#)); do
    case $1 in
      --dev) mode=dev; shift ;;
      --release) mode=release; shift ;;
      -h|--help) echo "usage: bash tests/bootstrap/incremental_build.sh [--dev|--release] <compiler> <cache> <output>"; exit 0 ;;
      --*) echo "incremental_build: unknown option $1" >&2; exit 2 ;;
      *) break ;;
    esac
  done
  (($# == 3)) || { echo "usage: bash tests/bootstrap/incremental_build.sh [--dev|--release] <compiler> <cache> <output>" >&2; exit 2; }

  compiler=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
  cache=$2/$mode
  local output_dir output
  output_dir=$(mkdir -p "$(dirname "$3")" && cd "$(dirname "$3")" && pwd)
  output="$output_dir/$(basename "$3")"
  if [[ $output -ef $compiler || $output == "$HOME/.cache/sal-selfhost/sal3-seed" || $output == "$HOME/.cache/sal-selfhost/sal2-seed" ]]; then
    echo "incremental_build: choose a distinct output, never the bootstrap compiler" >&2; exit 1
  fi

  shards="$cache/shards"; mkdir -p "$shards"
  acquire_cache_lock
  work=$(mktemp -d "$cache/work.XXXXXX")
  trap 'rm -rf "$work"; release_cache_lock' EXIT

  units_bin="$cache/incremental_units"
  "$compiler" build --entry tests::bootstrap::incremental_units::main \
    kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal util/sha256.sal \
    tests/bootstrap/host_support.sal tests/bootstrap/host_process.sal \
    tests/bootstrap/incremental_cache.sal tests/bootstrap/incremental_units.sal \
    -o "$work/incremental_units" >/dev/null
  mv -f "$work/incremental_units" "$units_bin"

  triple=$("$units_bin" --triple)
  sources=(); while IFS= read -r line; do [[ -n $line ]] && sources+=("$line"); done < <("$units_bin" --sources)
  ((${#sources[@]} > 0)) || { echo "incremental_build: no sources found" >&2; exit 1; }

  jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN || echo 1)
  hash_tool="shasum -a 256"; command -v sha256sum >/dev/null 2>&1 && hash_tool=sha256sum
  clang_ver=$(clang --version | head -n 1)
  comp_hash=$($hash_tool < "$compiler" | awk '{print $1}')
  local darwin=0; [[ $triple == *apple* || $triple == *darwin* ]] && darwin=1

  local llvm_flags=(-O2 -flto=thin) rt_flags=(-O2 -flto=thin) link_flags=(-O2 -flto=thin)
  if [[ $mode == dev ]]; then llvm_flags=(-O0); rt_flags=(-O2); link_flags=()
  elif ((darwin == 1)); then link_flags+=("-Wl,-cache_path_lto,$cache/thinlto")
  else link_flags+=("-fuse-ld=lld" "-Wl,--thinlto-cache-dir=$cache/thinlto"); fi

  switches=()
  if [[ $mode == release ]]; then
    printf 'function probe() returns Int\ndo\n  return 0\nend\n' > "$work/probe.sal"
    if "$compiler" emit llvm --runtime-calls --triple "$triple" "$work/probe.sal" >/dev/null 2>&1; then switches=(--runtime-calls); fi
  fi

  local identity="${clang_ver}|${triple}|${mode}|${switches[*]:-}|$(cat tests/bootstrap/sal1_main.c | $hash_tool | awk '{print $1}')"
  local initial_key; initial_key=$("$units_bin" --emission-key "$compiler" "$identity")
  emit_shards_if_stale "$initial_key"

  local rt_rows rt_lls=() shard_lls=() objs=() idx ll
  rt_rows=$("$units_bin" --refresh-runtime "$compiler" "$shards" --triple "$triple")
  while IFS=$'\t' read -r _ ll _; do [[ -n $ll ]] && rt_lls+=("$ll"); done <<< "$rt_rows"
  for idx in $(seq -w 0 63); do shard_lls+=("$shards/shard_00$idx.ll"); done
  mkdir -p "$work/recompiled_shards" "$work/recompiled_rt"
  compile_ir "${llvm_flags[*]}" "$work/recompiled_shards" "${shard_lls[@]}"
  compile_ir "${rt_flags[*]}" "$work/recompiled_rt" "${rt_lls[@]}"
  local main_obj="$shards/sal1_main.o" main_keyfile="$shards/sal1_main.okey" changed_main=0
  local main_in_hash main_key saved_main_key saved_main_obj actual_main_obj
  main_in_hash=$($hash_tool < tests/bootstrap/sal1_main.c | awk '{print $1}')
  main_key=$(printf '%s\n%s\n' "${clang_ver}|${triple}|${rt_flags[*]}" "$main_in_hash" | $hash_tool | awk '{print $1}')
  actual_main_obj=""
  if [[ -f $main_obj && -f $main_keyfile ]]; then
    read -r saved_main_key saved_main_obj < "$main_keyfile" || true
    actual_main_obj=$($hash_tool < "$main_obj" | awk '{print $1}')
  fi
  if [[ ${saved_main_key:-} != "$main_key" || -z ${saved_main_obj:-} || $actual_main_obj != "${saved_main_obj:-}" ]]; then
    clang "${rt_flags[@]}" -std=c11 -pthread -DSAL_SELFHOST -c tests/bootstrap/sal1_main.c -o "$main_obj.tmp.$$"
    mv -f "$main_obj.tmp.$$" "$main_obj"
    actual_main_obj=$($hash_tool < "$main_obj" | awk '{print $1}')
    printf '%s %s\n' "$main_key" "$actual_main_obj" > "$main_keyfile.tmp.$$"
    mv -f "$main_keyfile.tmp.$$" "$main_keyfile"
    changed_main=1
  fi

  local changed_shards changed_rt
  changed_shards=$(find "$work/recompiled_shards" -type f | wc -l | tr -d ' ')
  changed_rt=$(find "$work/recompiled_rt" -type f | wc -l | tr -d ' ')
  local reuse=0
  if ((changed_shards == 0 && changed_rt == 0 && changed_main == 0)) && [[ -x $output && -f "$cache/binary.sha256" ]]; then
    local saved_out saved_bin_hash saved_link_main actual_bin_hash
    read -r saved_bin_hash saved_link_main saved_out < "$cache/binary.sha256" || true
    actual_bin_hash=$($hash_tool < "$output" | awk '{print $1}')
    if [[ $saved_out == "$output" && $actual_bin_hash == "$saved_bin_hash" && $saved_link_main == "$actual_main_obj" ]]; then reuse=1; fi
  fi

  local final_key; final_key=$("$units_bin" --emission-key "$compiler" "$identity")
  [[ $final_key == "$initial_key" ]] || { echo "incremental_build: inputs changed during build" >&2; exit 1; }

  if ((reuse == 0)); then
    objs=("$main_obj")
    for ll in "${shard_lls[@]}" "${rt_lls[@]}"; do objs+=("${ll%.ll}.o"); done
    clang "${link_flags[@]+"${link_flags[@]}"}" -pthread "${objs[@]}" -lm -o "$work/compiler"
    mv -f "$work/compiler" "$output"
    printf '%s %s %s\n' "$($hash_tool < "$output" | awk '{print $1}')" "$actual_main_obj" "$output" > "$cache/binary.sha256"
  fi
  printf '%s\n' "$comp_hash" > "$cache/compiler.sha256"
  if [[ $mode == dev ]]; then save_source_snapshots; fi
  echo "compiled ${changed_shards}/64 shards"
}

run_incremental_build "$@"
