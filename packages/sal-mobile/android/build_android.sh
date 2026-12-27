#!/usr/bin/env bash
# Cross-compile a SAL application for Android NDK (Vulkan 1.3) and package an APK or AAB via Gradle.
# Targets: aarch64-linux-android (arm64-v8a) and x86_64-linux-android (x86_64).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_NAME="${SAL_APP_NAME:-SalApp}"
BUNDLE_ID="${SAL_BUNDLE_ID:-org.sallang.app}"
MIN_SDK="${SAL_MIN_ANDROID_SDK:-29}"
SAL_BIN="${SAL_BIN:-sal3}"
ENTRY_FILE="${SAL_ENTRY_FILE:-}"
ABI_MODE="all"
PACKAGE_FORMAT="apk"
BUILD_TYPE="debug"
OUT_DIR="${SCRIPT_DIR}/build"
NDK_HOME="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
DRY_RUN=0

print_android_usage() {
  cat <<USAGE
Usage: $(basename "$0") --entry FILE.sal [options]

Options:
  --entry PATH       SAL entry source file to compile into libsal_app.a
  --abi MODE         arm64-v8a | x86_64 | all (default: ${ABI_MODE})
  --min-sdk LEVEL    Minimum Android API level (default: ${MIN_SDK})
  --format FMT       apk | aab (default: ${PACKAGE_FORMAT})
  --release          Build release artifact instead of debug
  --out DIR          Intermediate output directory (default: ${OUT_DIR})
  --sal-bin PATH     Path to sal3 compiler binary (default: ${SAL_BIN})
  --ndk PATH         Override ANDROID_NDK_HOME
  --dry-run          Print build plan without executing toolchain commands
  -h, --help         Show this help message
USAGE
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --entry) ENTRY_FILE="$2"; shift 2 ;;
    --abi) ABI_MODE="$2"; shift 2 ;;
    --min-sdk) MIN_SDK="$2"; shift 2 ;;
    --format) PACKAGE_FORMAT="$2"; shift 2 ;;
    --release) BUILD_TYPE="release"; shift ;;
    --out) OUT_DIR="$2"; shift 2 ;;
    --sal-bin) SAL_BIN="$2"; shift 2 ;;
    --ndk) NDK_HOME="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) print_android_usage; exit 0 ;;
    *) echo "error: unknown option: $1" >&2; print_android_usage >&2; exit 2 ;;
  esac
done

exec_android_step() {
  if [[ "$DRY_RUN" -eq 1 ]]; then
    printf '[dry-run]'
    printf ' %q' "$@"
    printf '\n'
  else
    "$@"
  fi
}

detect_ndk_host_tag() {
  local os_name arch_name
  os_name="$(uname -s)"
  arch_name="$(uname -m)"
  case "${os_name}" in
    Darwin) echo "darwin-x86_64" ;;
    Linux)
      if [[ "${arch_name}" == "aarch64" || "${arch_name}" == "arm64" ]]; then
        echo "linux-aarch64"
      else
        echo "linux-x86_64"
      fi
      ;;
    *) echo "linux-x86_64" ;;
  esac
}

if [[ -z "${ENTRY_FILE}" ]]; then
  echo "error: --entry FILE.sal is required" >&2
  print_android_usage >&2
  exit 2
fi

if [[ "$DRY_RUN" -eq 0 && ! -f "${ENTRY_FILE}" ]]; then
  echo "error: entry file not found: ${ENTRY_FILE}" >&2
  exit 2
fi

if [[ -z "${NDK_HOME}" ]]; then
  if [[ "$DRY_RUN" -eq 1 ]]; then
    NDK_HOME="/opt/android-ndk"
  else
    echo "error: set ANDROID_NDK_HOME or pass --ndk" >&2
    exit 2
  fi
fi

HOST_TAG="$(detect_ndk_host_tag)"
TOOLCHAIN_BIN="${NDK_HOME}/toolchains/llvm/prebuilt/${HOST_TAG}/bin"
LLVM_AR="${TOOLCHAIN_BIN}/llvm-ar"

compile_android_abi() {
  local abi="$1"
  local triple="$2"
  local clang_bin="${TOOLCHAIN_BIN}/${triple}${MIN_SDK}-clang"
  local abi_build="${OUT_DIR}/${abi}"
  local jni_dir="${SCRIPT_DIR}/app/src/main/jniLibs/${abi}"

  exec_android_step mkdir -p "${abi_build}" "${jni_dir}"
  exec_android_step "${SAL_BIN}" emit llvm --triple "${triple}${MIN_SDK}" -o "${abi_build}/sal_app.ll" "${ENTRY_FILE}"
  exec_android_step "${clang_bin}" -O2 -fPIC -c "${abi_build}/sal_app.ll" -o "${abi_build}/sal_app.o"
  local bridge_src="${SCRIPT_DIR}/app/src/main/cpp/sal_android_bridge.c"
  if [[ ! -f "${bridge_src}" ]]; then bridge_src="${SCRIPT_DIR}/sal_android_bridge.c"; fi
  exec_android_step "${clang_bin}" -O2 -fPIC -std=c11 -I"${SCRIPT_DIR}" -I"${SCRIPT_DIR}/app/src/main/cpp" -c "${bridge_src}" -o "${abi_build}/sal_android_bridge.o"
  exec_android_step "${LLVM_AR}" rcs "${jni_dir}/libsal_app.a" "${abi_build}/sal_app.o" "${abi_build}/sal_android_bridge.o"
}

case "${ABI_MODE}" in
  arm64-v8a)
    compile_android_abi "arm64-v8a" "aarch64-linux-android"
    ;;
  x86_64)
    compile_android_abi "x86_64" "x86_64-linux-android"
    ;;
  all)
    compile_android_abi "arm64-v8a" "aarch64-linux-android"
    compile_android_abi "x86_64" "x86_64-linux-android"
    ;;
  *)
    echo "error: invalid --abi mode: ${ABI_MODE}" >&2
    exit 2
    ;;
esac

if [[ -d "${SCRIPT_DIR}/shaders" ]]; then
  exec_android_step mkdir -p "${SCRIPT_DIR}/app/src/main/assets/shaders"
  while IFS= read -r -d '' spv_file; do
    exec_android_step cp "${spv_file}" "${SCRIPT_DIR}/app/src/main/assets/shaders/"
  done < <(find "${SCRIPT_DIR}/shaders" -maxdepth 1 -name '*.spv' -print0 | sort -z)
fi

GRADLE_TASK="assembleDebug"
if [[ "${PACKAGE_FORMAT}" == "aab" ]]; then
  if [[ "${BUILD_TYPE}" == "release" ]]; then
    GRADLE_TASK="bundleRelease"
  else
    GRADLE_TASK="bundleDebug"
  fi
elif [[ "${BUILD_TYPE}" == "release" ]]; then
  GRADLE_TASK="assembleRelease"
fi

GRADLE_CMD="${SCRIPT_DIR}/gradlew"
if [[ "$DRY_RUN" -eq 0 && ! -x "${GRADLE_CMD}" ]]; then
  GRADLE_CMD="gradle"
fi

exec_android_step "${GRADLE_CMD}" -p "${SCRIPT_DIR}" "${GRADLE_TASK}"
echo "Android build complete (${ABI_MODE}, ${PACKAGE_FORMAT}/${BUILD_TYPE}) for ${APP_NAME} (${BUNDLE_ID})"
