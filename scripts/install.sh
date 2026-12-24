#!/bin/sh
# Installs the SAL compiler. Homepage: https://sal-lang.org
#
#   curl -fsSL https://sal-lang.org/install.sh | sh
#   curl -fsSL https://sal-lang.org/install.sh | sh -s -- --version 0.1.0
#   sh install.sh --tarball sal-0.1.0-linux-x86_64.tar.gz
set -eu

usage() {
    cat <<'EOF'
usage: install.sh [--version VERSION | --tarball PATH] [--force]
  --version V     install this release instead of the latest one
  --tarball PATH  install a local tarball; PATH.sha256 must lie beside it
  --force         replace a `sal` or `sal3` command that is not from here
Environment:
  SAL_HOME              where SAL goes (default: ~/.sal)
  SAL_BIN_DIR           where the commands are linked (default: ~/.local/bin)
  SAL_RELEASE_BASE_URL  where releases come from
                        (default: https://github.com/sace-dev/sal-selfhost/releases)
Homepage: https://sal-lang.org
EOF
}

say() { printf '%s\n' "sal: $*"; }
die() { printf '%s\n' "sal: $*" >&2; exit 1; }

detect_platform() {
    case $(uname -s) in
        Linux) os=linux ;;
        Darwin) os=macos ;;
        *) die "there is no SAL release for $(uname -s)" ;;
    esac
    case $(uname -m) in
        x86_64 | amd64) arch=x86_64 ;;
        arm64 | aarch64) arch=arm64 ;;
        *) die "there is no SAL release for $(uname -m) processors" ;;
    esac
    # A shell under Rosetta says x86_64 on an ARM Mac.
    if [ "$os" = macos ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null || true)" = 1 ]; then
        arch=arm64
    fi
}

# fetch URL FILE
fetch() {
    if command -v curl >/dev/null 2>&1; then
        case $1 in
            https://*) curl -fsSL --proto '=https' --retry 3 -o "$2" "$1" ;;
            *) curl -fsSL --retry 3 -o "$2" "$1" ;;
        esac
    elif command -v wget >/dev/null 2>&1; then
        wget -q -O "$2" "$1"
    else
        die "curl or wget is needed to download SAL"
    fi
}

download() {
    base=${SAL_RELEASE_BASE_URL:-https://github.com/sace-dev/sal-selfhost/releases}
    base=${base%/}
    if [ -z "$version" ]; then
        fetch "$base/latest/download/VERSION" "$work/VERSION" ||
            die "cannot find the latest release at $base"
        version=$(head -n 1 "$work/VERSION")
    fi
    version=${version#v}
    case $version in
        '' | *[!0-9A-Za-z.-]*) die "bad version: $version" ;;
    esac
    file=sal-$version-$os-$arch.tar.gz
    say "downloading $file"
    fetch "$base/download/v$version/$file" "$work/$file" ||
        die "cannot download $base/download/v$version/$file (is there a release for $os-$arch?)"
    fetch "$base/download/v$version/$file.sha256" "$work/$file.sha256" ||
        die "cannot download the checksum of $file"
    tarball=$work/$file
}

verify_checksum() {
    [ -f "$tarball" ] || die "no such file: $tarball"
    [ -f "$tarball.sha256" ] || die "no checksum: $tarball.sha256 is missing"
    expected=$(head -n 1 "$tarball.sha256")
    expected=${expected%% *}
    if command -v sha256sum >/dev/null 2>&1; then
        actual=$(sha256sum < "$tarball")
    elif command -v shasum >/dev/null 2>&1; then
        actual=$(shasum -a 256 < "$tarball")
    else
        die "sha256sum or shasum is needed to verify the download"
    fi
    actual=${actual%% *}
    [ "$actual" = "$expected" ] || die "the checksum of $tarball is $actual, not $expected"
    say "checksum ok"
}

# check_sal COMMAND: checks a small program with it.
check_sal() {
    printf 'function answer() returns Int\ndo\n  return 42\nend\n' > "$work/answer.sal"
    if ! "$1" check "$work/answer.sal" > "$work/output" 2>&1; then
        cat "$work/output" >&2
        return 1
    fi
}

same_folder() {
    [ -d "$1" ] && [ -d "$2" ] && [ "$(cd "$1" && pwd -P)" = "$(cd "$2" && pwd -P)" ]
}

# Commands of the same name may belong to something else.
check_links() {
    if same_folder "$bin_dir" "$home/bin"; then return; fi
    for name in sal sal3; do
        link=$bin_dir/$name
        if [ -h "$link" ] && [ "$(readlink "$link")" = "$home/bin/sal" ]; then continue; fi
        if [ -d "$link" ] && [ ! -h "$link" ]; then die "$link is a folder"; fi
        if [ -e "$link" ] || [ -h "$link" ]; then
            [ "$force" = 1 ] ||
                die "$link exists and is not from this installation: pass --force or set SAL_BIN_DIR"
        fi
    done
}

parts='bin lib libexec share licenses LICENSE README.md VERSION'

# Runs on every exit. An interrupted replacement goes back to the old version.
clean_up() {
    status=$?
    trap - EXIT
    if [ "$replacing" = 1 ]; then
        for part in $parts; do
            if [ -e "$work/old/$part" ]; then
                rm -rf "${home:?}/${part:?}"
                mv "$work/old/$part" "$home/$part"
            elif [ ! -e "$release/$part" ]; then
                rm -rf "${home:?}/${part:?}"
            fi
        done
    fi
    rm -rf "${work:?}"
    exit "$status"
}

replace_home() {
    for part in $parts; do
        # Older releases have no licenses.
        [ -e "$release/$part" ] || [ "$part" = licenses ] || die "$tarball has no $part"
    done
    mkdir "$work/old"
    replacing=1
    for part in $parts; do
        if [ -e "$home/$part" ]; then mv "$home/$part" "$work/old/$part"; fi
        if [ -e "$release/$part" ]; then mv "$release/$part" "$home/$part"; fi
    done
    replacing=0
}

link_commands() {
    mkdir -p "$bin_dir"
    if same_folder "$bin_dir" "$home/bin"; then
        ln -sf sal "$bin_dir/sal3"
        return
    fi
    for name in sal sal3; do
        rm -f "${bin_dir:?}/${name:?}"
        ln -s "$home/bin/sal" "$bin_dir/$name"
    done
}

show_next_steps() {
    say "installed SAL $(cat "$home/VERSION") in $home"
    case :$PATH: in
        *:"$bin_dir":*)
            found=$(command -v sal || true)
            if [ "$found" != "$bin_dir/sal" ]; then
                say "note: \`sal\` still means $found, which is earlier on your PATH"
            fi ;;
        *)
            say "$bin_dir is not on your PATH. Add this line to ~/.profile, ~/.bashrc or ~/.zshrc:"
            # shellcheck disable=SC2016 # the shell that reads the line expands PATH
            printf '\n    export PATH="%s:$PATH"\n\n' "$bin_dir" ;;
    esac
    command -v clang >/dev/null 2>&1 ||
        say "note: clang was not found. \`sal test\` and native programs need it (on Linux with lld)."
    say "try: sal --help"
}

main() {
    version='' tarball='' force=0
    while [ $# -gt 0 ]; do
        case $1 in
            --version | --tarball)
                if [ $# -lt 2 ] || [ -z "$2" ]; then usage >&2; exit 2; fi
                if [ "$1" = --version ]; then version=$2; else tarball=$2; fi
                shift ;;
            --force) force=1 ;;
            -h | --help) usage; exit 0 ;;
            *) usage >&2; exit 2 ;;
        esac
        shift
    done
    if [ -n "$version" ] && [ -n "$tarball" ]; then usage >&2; exit 2; fi

    home=${SAL_HOME:-${HOME:?set HOME or SAL_HOME}/.sal}
    bin_dir=${SAL_BIN_DIR:-${HOME:?set HOME or SAL_BIN_DIR}/.local/bin}
    case $home in /*) ;; *) home=$PWD/$home ;; esac
    case $bin_dir in /*) ;; *) bin_dir=$PWD/$bin_dir ;; esac
    home=${home%/} bin_dir=${bin_dir%/}
    # Its folders are replaced as a whole, so nothing else may live there.
    if [ -z "$home" ] || { [ -d "$home" ] && [ -n "$(ls -A "$home")" ] && [ ! -f "$home/libexec/sal" ]; }; then
        die "SAL_HOME=${home:-/} holds other files: choose a new or empty folder"
    fi

    detect_platform
    check_links
    mkdir -p "$home"
    work=$(mktemp -d "$home/.install.XXXXXX")
    replacing=0
    trap clean_up EXIT
    trap 'exit 130' INT
    trap 'exit 143' HUP TERM
    [ -n "$tarball" ] || download
    verify_checksum

    mkdir "$work/new"
    tar -xzf "$tarball" -C "$work/new"
    set -- "$work/new"/sal-*
    if [ $# -ne 1 ] || [ ! -x "$1/bin/sal" ]; then die "$tarball is not a SAL release"; fi
    release=$1
    check_sal "$release/bin/sal" ||
        die "this release does not run here. It is for $os-$arch, and on Linux it needs glibc (not musl) 2.34 or later"

    replace_home
    link_commands
    check_sal "$bin_dir/sal" || die "$bin_dir/sal does not run"
    show_next_steps
}

# Last, so that a download cut short runs nothing.
main "$@"
