#!/usr/bin/env bash
# Packs one SAL release: sal-<version>-<os>-<arch>.tar.gz and its .sha256.
#
#   bin/sal                    starts libexec/sal by its real path
#   libexec/sal                the compiler, byte for byte the --bin file
#   lib/libsal_rt.a            the pure-SAL runtime that programs link with
#   lib/libsal_stdlib_ffi.a    the Rust library behind the hosted standard library
#   share/sal/stdlib/          the standard library, for --stdlib
#   share/sal/runtime/sal/     pure-SAL runtime sources, which `sal test` compiles
#   licenses/                  notices of what is inside libsal_stdlib_ffi.a
#   LICENSE README.md VERSION
#
# The compiler looks for ../share/sal beside the path it was started with. A
# bare `sal` from PATH has no such path, so bin/sal is a launcher that adds it.
set -euo pipefail
export LC_ALL=C TZ=UTC COPYFILE_DISABLE=1 ZERO_AR_DATE=1
umask 022

die() { echo "package_release: $*" >&2; exit 1; }
say() { echo "package_release: $*"; }
usage() {
    cat <<'EOF'
usage: bash scripts/package_release.sh --version VERSION [options]
  --bin PATH      compiler to pack (default: sal3 on PATH)
  --version V     for example 0.1.0 or 0.2.0-rc.1, without a leading v
  --hosted PATH   libsal_stdlib_ffi.a to pack (default: the one that
                  runtime/stdlib_ffi/build_archive.sh makes, built if missing).
                  Its notices come from Cargo.lock, so it must be made of
                  this checkout. That needs Cargo.
  --out DIR       where the tarball goes (default: build/release)
  --bundle-llvm   Linux only: add llc and ld.lld with the libraries they need.
                  LLVM and those libraries have licenses of their own, so add
                  the notices before you publish such a tarball.
  --smoke-test    unpack the tarball in a clean place and use every command
Environment: CC (default clang), LLVM_BIN_DIR (where llc and ld.lld are),
SOURCE_DATE_EPOCH (time stamp of the packed files), MACOSX_DEPLOYMENT_TARGET
(oldest macOS for the runtime, default 14.0; set it for the bootstrap too).
EOF
}

bin='' version='' out='' hosted='' bundle=false smoke=false
while (($#)); do
    case $1 in
        --bin|--version|--out|--hosted)
            (($# >= 2)) && [[ -n $2 ]] || { usage >&2; exit 2; }
            case $1 in
                --bin) bin=$2 ;;
                --version) version=$2 ;;
                --out) out=$2 ;;
                --hosted) hosted=$2 ;;
            esac
            shift ;;
        --bundle-llvm) bundle=true ;;
        --smoke-test) smoke=true ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done

[[ -n $version ]] || { usage >&2; exit 2; }
[[ $version =~ ^[0-9][0-9A-Za-z.-]*$ ]] || die "bad version: $version"
bin=${bin:-$(command -v sal3 || true)}
[[ -n $bin ]] || die "no sal3 on PATH: pass --bin"
[[ -f $bin && -x $bin ]] || die "not an executable file: $bin"
bin=$(cd "$(dirname "$bin")" && pwd)/$(basename "$bin")
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
out=${out:-$repo/build/release}
mkdir -p "$out"
out=$(cd "$out" && pwd)
if [[ -n $hosted ]]; then
    [[ -f $hosted ]] || die "no such file: $hosted"
    hosted=$(cd "$(dirname "$hosted")" && pwd)/$(basename "$hosted")
fi
cd "$repo"

case $(uname -s) in
    Linux) os=linux ;;
    Darwin)
        os=macos
        # The oldest macOS that the packed runtime supports. The compiler got its own from the bootstrap.
        export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-14.0}" ;;
    *) die "unsupported system: $(uname -s)" ;;
esac
case $(uname -m) in
    x86_64|amd64) arch=x86_64 ;;
    arm64|aarch64) arch=arm64 ;;
    *) die "unsupported processor: $(uname -m)" ;;
esac
"$bin" --help >/dev/null 2>&1 || die "$bin does not run on this machine"
if $bundle && [[ $os != linux ]]; then
    die "--bundle-llvm is for Linux: on macOS, SAL links with the clang of the Xcode tools"
fi

cc=${CC:-clang}
command -v "$cc" >/dev/null || die "$cc is needed to compile the runtime"
name=sal-$version-$os-$arch
work=$(mktemp -d "${TMPDIR:-/tmp}/sal-package.XXXXXX")
trap 'rm -rf "${work:?}"' EXIT
stage=$work/$name
mkdir -p "$stage"/{bin,lib,libexec,share/sal/runtime/sal} "$work/objects"

# Writes a launcher to bin/$1. Its last lines come from standard input and may
# use $root, the folder of the release.
write_launcher() {
    {
        cat <<'EOF'
#!/bin/sh
self=$0
case $self in
    */*) ;;
    *) self=$(command -v -- "$self") ;;
esac
while [ -h "$self" ]; do
    target=$(readlink "$self")
    case $target in
        /*) self=$target ;;
        *) self=${self%/*}/$target ;;
    esac
done
root=$(CDPATH='' cd -- "${self%/*}/.." && pwd -P) || exit 1
EOF
        cat
    } > "$stage/bin/$1"
    chmod 755 "$stage/bin/$1"
}

cp "$bin" "$stage/libexec/sal"
write_launcher sal <<'EOF'
# Clang looks on PATH for a linker that the machine itself does not have.
if [ -x "$root/bin/ld.lld" ]; then
    PATH=$PATH:$root/bin
    export PATH
fi
exec "$root/libexec/sal" "$@"
EOF

host_triple=$("$cc" -x c -S -emit-llvm -o - - </dev/null | awk -F'"' '/^target triple =/ { print $2 }')
host_triple=${host_triple:-$("$cc" -dumpmachine)}
slab_flags=()
if "$bin" emit llvm --elide-proved --triple "$host_triple" runtime/sal/slab_abi.sal >/dev/null 2>&1; then
    slab_flags+=(--elide-proved)
fi
if "$bin" emit llvm --builtin-runtime --triple "$host_triple" runtime/sal/slab_abi.sal >/dev/null 2>&1; then
    slab_flags+=(--builtin-runtime)
fi
abi_modules=(slab glue fiber containers fiber_ctx channel scope reactor values slots)
rt_objs=()
for abi in "${abi_modules[@]}"; do
    "$bin" emit llvm "${slab_flags[@]+"${slab_flags[@]}"}" --triple "$host_triple" \
        "runtime/sal/${abi}_abi.sal" -o "$work/objects/sal_rt_${abi}_sal.ll"
    "$cc" -O2 -x ir -c "$work/objects/sal_rt_${abi}_sal.ll" -o "$work/objects/sal_rt_${abi}_sal.o"
    rt_objs+=("sal_rt_${abi}_sal.o")
done
"$bin" emit llvm "${slab_flags[@]+"${slab_flags[@]}"}" --triple "$host_triple" \
    runtime/sal/rt_core_*.sal -o "$work/objects/sal_rt_group_core.ll"
"$bin" emit llvm "${slab_flags[@]+"${slab_flags[@]}"}" --triple "$host_triple" \
    runtime/sal/rt_collections_*.sal -o "$work/objects/sal_rt_group_collections.ll"
"$bin" emit llvm "${slab_flags[@]+"${slab_flags[@]}"}" --triple "$host_triple" \
    runtime/sal/rt_values_dec.sal runtime/sal/rt_values_queue.sal -o "$work/objects/sal_rt_group_values.ll"
os_files=("runtime/sal/epoch_wake.sal" "runtime/sal/host_interface.sal")
for f in runtime/sal/rt_os_*.sal; do
    [[ $f == *_tests.sal ]] && continue
    if [[ $host_triple == *windows* || $host_triple == *mingw* || $host_triple == *msvc* ]]; then
        [[ $f == *poller_epoll.sal || $f == *poller_kqueue.sal ]] && continue
    elif [[ $host_triple == *apple* || $host_triple == *darwin* ]]; then
        [[ $f == *poller_epoll.sal || $f == *rt_os_windows*.sal ]] && continue
    else
        [[ $f == *poller_kqueue.sal || $f == *rt_os_windows*.sal ]] && continue
    fi
    os_files+=("$f")
done
"$bin" emit llvm "${slab_flags[@]+"${slab_flags[@]}"}" --triple "$host_triple" \
    "${os_files[@]}" -o "$work/objects/sal_rt_group_os.ll"
for part in core collections values os; do
    "$cc" -O2 -x ir -c "$work/objects/sal_rt_group_${part}.ll" -o "$work/objects/sal_rt_group_${part}.o"
    rt_objs+=("sal_rt_group_${part}.o")
done
(cd "$work/objects" && ar rcs "$stage/lib/libsal_rt.a" "${rt_objs[@]}")

if [[ -z $hosted ]]; then
    hosted=${CARGO_TARGET_DIR:-runtime/stdlib_ffi/target}/release/libsal_stdlib_ffi.a
    [[ -f $hosted ]] || bash runtime/stdlib_ffi/build_archive.sh
fi
cp "$hosted" "$stage/lib/libsal_stdlib_ffi.a"
strip -S "$stage/lib/libsal_stdlib_ffi.a"
"$bin" build --stdlib=stdlib --entry scripts::library_notices::main \
    kernels/utf8.sal util/text.sal util/text_helpers.sal util/intern.sal util/text_index.sal util/sha256.sal \
    tests/bootstrap/host_support.sal tests/bootstrap/host_process.sal \
    scripts/accepted_licenses.sal scripts/notice_collector.sal scripts/library_notices.sal \
    -o "$work/library_notices" >/dev/null
"$work/library_notices" "$stage/licenses"

for abi in "${abi_modules[@]}"; do
    cp "runtime/sal/${abi}_abi.sal" "$stage/share/sal/runtime/sal/"
done
cp runtime/sal/epoch_wake.sal runtime/sal/host_interface.sal runtime/sal/rt_core_*.sal runtime/sal/rt_collections_*.sal \
   runtime/sal/rt_values_dec.sal runtime/sal/rt_values_queue.sal \
   runtime/sal/rt_os_*.sal runtime/sal/rt_test_runner.sal \
   "$stage/share/sal/runtime/sal/"
find stdlib -type f -name '*.sal' | sort > "$work/stdlib"
[[ -s $work/stdlib ]] || die "no sources under stdlib/"
while IFS= read -r source; do
    # --stdlib loads only what the compiler lists.
    grep -qw -- "${source#stdlib/}" shell/standard_library.sal || die "standardLibraryManifest lacks $source"
    mkdir -p "$stage/share/sal/$(dirname "$source")"
    cp "$source" "$stage/share/sal/$source"
done < "$work/stdlib"
cp LICENSE README.md "$stage/"
echo "$version" > "$stage/VERSION"

find_llvm_tool() {
    local folder
    for folder in "${LLVM_BIN_DIR:-}" "$(llvm-config --bindir 2>/dev/null || true)"; do
        if [[ -n $folder && -x $folder/$1 ]]; then echo "$folder/$1"; return; fi
    done
    command -v "$1" && return
    find /usr/lib/llvm-*/bin -name "$1" 2>/dev/null | sort -V | tail -n 1
}

# Libraries of a program as `name path`. Those of the C library are left out:
# they have to match the loader, so they always come from the host.
foreign_libraries() {
    ldd "$1" 2>/dev/null | awk '
        $2 == "=>" && $1 !~ /^(ld-linux.*|lib(c|m|dl|rt|util|pthread|resolv))\.so/ { print $1, $3 }'
}

# Distributions link these tools with shared libraries. Those go along, and only
# the tools see them.
bundle_llvm() {
    local tool path library source folder=$stage/libexec/llvm
    mkdir -p "$folder/lib"
    for tool in llc ld.lld; do
        path=$(find_llvm_tool "$tool")
        [[ -n $path ]] || die "cannot find $tool: set LLVM_BIN_DIR"
        cp -L "$path" "$folder/$tool"
        chmod 755 "$folder/$tool"
        strip "$folder/$tool"
        while read -r library source; do
            [[ $source == /* ]] || die "$tool needs $library, which is missing here"
            [[ -f $folder/lib/$library ]] || cp -L "$source" "$folder/lib/$library"
        done < <(foreign_libraries "$path")
        while read -r library source; do
            [[ $source == "$folder"/* ]] || die "$tool would still load $source"
        done < <(LD_LIBRARY_PATH=$folder/lib foreign_libraries "$folder/$tool")
        write_launcher "$tool" <<EOF
LD_LIBRARY_PATH=\$root/libexec/llvm/lib
export LD_LIBRARY_PATH
exec "\$root/libexec/llvm/$tool" "\$@"
EOF
    done
}
if $bundle; then bundle_llvm; fi

# Equal inputs give equal tarballs: fixed order, owner, modes and times. 1980 is
# the default because tar warns about files from 1970.
epoch=${SOURCE_DATE_EPOCH:-315532800}
stamp=$(date -u -d "@$epoch" +%Y%m%d%H%M.%S 2>/dev/null || date -u -r "$epoch" +%Y%m%d%H%M.%S)
chmod -R u=rwX,go=rX "$stage"
find "$stage" -exec touch -h -t "$stamp" {} +
(cd "$work" && find "$name" ! -type d | sort > files)
if [[ $(tar --version) == *"GNU tar"* ]]; then
    ownership=(--owner=0 --group=0 --numeric-owner)
else
    ownership=(--uid 0 --gid 0 --numeric-owner)
fi
tarball=$out/$name.tar.gz
(cd "$work" && tar -cf - "${ownership[@]}" -T files) | gzip -9n > "$work/tarball"
mv "$work/tarball" "$tarball"
if command -v sha256sum >/dev/null; then
    (cd "$out" && sha256sum "$name.tar.gz" > "$name.tar.gz.sha256")
else
    (cd "$out" && shasum -a 256 "$name.tar.gz" > "$name.tar.gz.sha256")
fi
say "$tarball ($(wc -c < "$tarball" | tr -d ' ') bytes)"
say "sha256 $(cut -d' ' -f1 "$tarball.sha256")"

# Runs a command as a new user would: an empty HOME, the system PATH and no
# runtime/ or stdlib/ in the current folder. $1 is the expected exit status.
expect() {
    local wanted=$1 status=0
    shift
    env -i HOME="$clean/home" PATH="$clean/links:/usr/bin:/bin" TMPDIR="$clean/tmp" \
        "$@" > "$clean/output" 2>&1 || status=$?
    if [[ $status != "$wanted" ]]; then
        cat "$clean/output" >&2
        die "smoke test: '$*' exited with $status, not $wanted"
    fi
}
expect_line() {
    grep -qE "$1" "$clean/output" && return
    cat "$clean/output" >&2
    die "smoke test: no line matches '$1'"
}

smoke_test() {
    local sal=$clean/$name/bin/sal archive=$clean/$name/lib/libsal_rt.a
    mkdir -p "$clean"/{home,tmp,links,project}
    tar -xzf "$tarball" -C "$clean"
    cp examples/hello_sal.sal "$clean/project/"
    cd "$clean/project"

    expect 0 "$sal" check hello_sal.sal
    say "smoke: check ok"
    expect 0 "$sal" fmt --check hello_sal.sal
    say "smoke: fmt --check ok"
    # The VM cannot print, so this calls a pure function and not main.
    expect 0 "$sal" run hello_sal.sal transferFee 2000
    expect_line '= 20$'
    say "smoke: run ok"
    expect 0 "$sal" test hello_sal.sal
    expect_line '^PASS a failed transfer changes nothing'
    expect_line '^PASS law netIsNeverNegative'
    say "smoke: test ok (native)"
    # `deposit` can overflow and `collectFee` lacks a non-negative precondition
    # on `withdrawal.amount`. The prover has to find both, and `prove` exits
    # with 1 when anything is refuted.
    expect 1 "$sal" prove hello_sal.sal
    expect_line '^PROVED +netIsNeverNegative#'
    expect_line '^REFUTED +collectFee#.*Requires'
    expect_line '^REFUTED +deposit#.*AddOverflow'
    expect_line '^prove: .* 2 refuted, 0 unknown'
    say "smoke: prove ok (law proved, collectFee requires and deposit overflow refuted)"

    # `build` writes LLVM IR. The runtime archive makes it a program.
    expect 0 "$sal" build --entry main --triple "$("$cc" -dumpmachine)" hello_sal.sal -o hello.ll
    expect 0 "$cc" -Wno-override-module -O2 hello.ll "$archive" -pthread -lm -o hello
    expect 188 ./hello # the low byte of the 1980 cents that arrive
    expect_line '^sending 2000 cents$'
    say "smoke: build ok, and the native program ran"

    # It compiles the packed runtime sources to bitcode, which needs no other file of the release.
    expect 0 "$sal" build --release --incremental -o hello_release hello_sal.sal
    expect 188 ./hello_release
    expect_line '^sending 2000 cents$'
    say "smoke: build --release ok"

    # From PATH through a symlink, as the installer sets it up.
    ln -s "$sal" "$clean/links/sal"
    expect 0 sal check --stdlib hello_sal.sal
    expect 0 sal test hello_sal.sal
    say "smoke: sal on PATH finds its library and runtime"

    # The standard library, with neither Rust nor a checkout in reach.
    local program
    for program in json:'^json: .*"count":\[1,2,3\]' files:'^fs: written by SAL$' \
        database:'^sqlite: SAL 2026$' web:'^http: POST /hello ping$' process:'^proc: child says hi$' \
        digest:'^crypto: 3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532$' \
        secure_web:'^https: trusted X25519MLKEM768$'; do
        expect 0 sal build --stdlib --entry "tests::package::${program%%:*}::main" -o "${program%%:*}" \
            "$repo/tests/package/${program%%:*}.sal"
        expect 0 "./${program%%:*}"
        expect_line "${program#*:}"
        say "smoke: $(head -n 1 "$clean/output")"
    done
    expect 0 sal build --release --stdlib --entry tests::package::files::main -o files_release "$repo/tests/package/files.sal"
    expect 0 ./files_release
    # The linker has to drop what a program does not call: the whole library is several times as large.
    for program in files files_release; do
        (($(wc -c < "$clean/project/$program") < 2000000)) || die "smoke test: $program has unused parts of the library"
    done
    say "smoke: build --release --stdlib ok"

    # Only programs that call the library need it, and the others say so.
    mv "$clean/$name/lib/libsal_stdlib_ffi.a" "$clean/hosted.a"
    expect 0 sal build --stdlib --entry tests::package::json::main -o pure "$repo/tests/package/json.sal"
    expect 0 ./pure
    expect 1 sal build --stdlib --entry tests::package::files::main -o hosted "$repo/tests/package/files.sal"
    expect_line 'need libsal_stdlib_ffi.a'
    mv "$clean/hosted.a" "$clean/$name/lib/libsal_stdlib_ffi.a"
    say "smoke: a pure program builds without the Rust library, a hosted one says that it is missing"

    if $bundle; then
        local tools=$clean/$name/bin
        expect 0 "$tools/llc" -O2 -filetype=obj -relocation-model=pic hello.ll -o hello.o
        expect 0 "$tools/ld.lld" --version
        expect 0 "$cc" "--ld-path=$tools/ld.lld" hello.o "$archive" -pthread -lm -o hello_llc
        expect 188 ./hello_llc
        say "smoke: bundled llc and ld.lld ok"
    fi
    say "smoke test passed"
}
if $smoke; then
    clean=$work/clean
    mkdir "$clean"
    (smoke_test)
fi
