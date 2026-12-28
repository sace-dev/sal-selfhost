#!/usr/bin/env bash
# Cross-compile a SAL application into an iOS MetalKit XCFramework / .app bundle.
# Targets: arm64-apple-ios (device) and arm64-apple-ios-simulator (Apple Silicon simulator).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_NAME="${SAL_APP_NAME:-SalApp}"
BUNDLE_ID="${SAL_BUNDLE_ID:-org.sallang.app}"
MIN_IOS_VERSION="${SAL_MIN_IOS_VERSION:-16.0}"
SAL_BIN="${SAL_BIN:-sal3}"
ENTRY_FILE="${SAL_ENTRY_FILE:-}"
OUT_DIR="${SCRIPT_DIR}/build"
TARGET_MODE="xcframework"
SIGN_MODE="adhoc"
SIGN_IDENTITY="${APPLE_SIGNING_IDENTITY:-}"
DRY_RUN=0

usage() {
  cat <<USAGE
Usage: $(basename "$0") --entry FILE.sal [options]

Options:
  --entry PATH         SAL entry source file to compile into libsal_app.a
  --app-name NAME      Application display / module name (default: ${APP_NAME})
  --bundle-id ID       Reverse-DNS bundle identifier (default: ${BUNDLE_ID})
  --min-ios VERSION    Minimum iOS deployment target (default: ${MIN_IOS_VERSION})
  --target MODE        device | simulator | xcframework | app (default: ${TARGET_MODE})
  --sign MODE          none | adhoc | developer (default: ${SIGN_MODE})
  --identity NAME      Signing identity for --sign developer (or APPLE_SIGNING_IDENTITY)
  --out DIR            Output directory (default: ${OUT_DIR})
  --sal-bin PATH       Path to sal3 compiler binary (default: ${SAL_BIN})
  --dry-run            Print build plan without executing toolchain commands
  -h, --help           Show this help message
USAGE
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --entry) ENTRY_FILE="$2"; shift 2 ;;
    --app-name) APP_NAME="$2"; shift 2 ;;
    --bundle-id) BUNDLE_ID="$2"; shift 2 ;;
    --min-ios) MIN_IOS_VERSION="$2"; shift 2 ;;
    --target) TARGET_MODE="$2"; shift 2 ;;
    --sign) SIGN_MODE="$2"; shift 2 ;;
    --identity) SIGN_IDENTITY="$2"; shift 2 ;;
    --out) OUT_DIR="$2"; shift 2 ;;
    --sal-bin) SAL_BIN="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "error: unknown option: $1" >&2; usage >&2; exit 2 ;;
  esac
done

run_cmd() {
  if [[ "$DRY_RUN" -eq 1 ]]; then
    printf '[dry-run]'
    printf ' %q' "$@"
    printf '\n'
  else
    "$@"
  fi
}

compile_slice() {
  local triple="$1"
  local sdk_name="$2"
  local min_flag="$3"
  local slice_dir="${OUT_DIR}/${sdk_name}"
  local ir_file="${slice_dir}/sal_app.ll"
  local obj_file="${slice_dir}/sal_app.o"
  local lib_file="${slice_dir}/libsal_app.a"
  local sdk_path="/Applications/Xcode.app/Contents/Developer/Platforms/${sdk_name}.platform/Developer/SDKs/${sdk_name}.sdk"

  if [[ "$DRY_RUN" -eq 0 ]]; then
    sdk_path="$(xcrun --sdk "${sdk_name}" --show-sdk-path)"
  fi

  run_cmd mkdir -p "${slice_dir}"
  run_cmd "${SAL_BIN}" emit llvm --triple "${triple}" -o "${ir_file}" "${ENTRY_FILE}"
  run_cmd xcrun --sdk "${sdk_name}" clang \
    -target "${triple}" \
    -isysroot "${sdk_path}" \
    "${min_flag}=${MIN_IOS_VERSION}" \
    -O2 -fPIC -c "${ir_file}" -o "${obj_file}"
  local bridge_obj="${slice_dir}/sal_ios_bridge.o"
  run_cmd xcrun --sdk "${sdk_name}" clang \
    -target "${triple}" \
    -isysroot "${sdk_path}" \
    "${min_flag}=${MIN_IOS_VERSION}" \
    -O2 -fPIC -std=c11 -I"${SCRIPT_DIR}" -c "${SCRIPT_DIR}/sal_ios_bridge.c" -o "${bridge_obj}"
  run_cmd xcrun --sdk "${sdk_name}" ar rcs "${lib_file}" "${obj_file}" "${bridge_obj}"
}

compile_metal_shaders() {
  local sdk_name="$1"
  local out_metallib="$2"
  local shader_dir="${SCRIPT_DIR}/shaders"
  [[ -d "${shader_dir}" ]] || return 0

  local metal_files=()
  while IFS= read -r -d '' file; do
    metal_files+=("${file}")
  done < <(find "${shader_dir}" -maxdepth 1 -name '*.metal' -print0 | sort -z)
  [[ ${#metal_files[@]} -gt 0 ]] || return 0

  local air_files=()
  run_cmd mkdir -p "${OUT_DIR}/air-${sdk_name}"
  for metal_file in "${metal_files[@]}"; do
    local base_name
    base_name="$(basename "${metal_file}" .metal)"
    local air_file="${OUT_DIR}/air-${sdk_name}/${base_name}.air"
    run_cmd xcrun --sdk "${sdk_name}" metal \
      -std=metal3.1 \
      -mios-version-min="${MIN_IOS_VERSION}" \
      -c "${metal_file}" -o "${air_file}"
    air_files+=("${air_file}")
  done
  run_cmd xcrun --sdk "${sdk_name}" metallib "${air_files[@]}" -o "${out_metallib}"
}

sign_bundle() {
  local bundle_path="$1"
  case "${SIGN_MODE}" in
    none)
      echo "Skipping codesign (--sign none)"
      ;;
    adhoc)
      run_cmd codesign --force --deep --sign - "${bundle_path}"
      ;;
    developer)
      if [[ -z "${SIGN_IDENTITY}" ]]; then
        echo "error: --sign developer requires --identity or APPLE_SIGNING_IDENTITY" >&2
        exit 2
      fi
      run_cmd codesign --force --deep --options runtime --timestamp --sign "${SIGN_IDENTITY}" "${bundle_path}"
      ;;
    *)
      echo "error: invalid --sign mode: ${SIGN_MODE}" >&2
      exit 2
      ;;
  esac
}

if [[ -z "${ENTRY_FILE}" ]]; then
  echo "error: --entry FILE.sal is required" >&2
  usage >&2
  exit 2
fi

if [[ "$DRY_RUN" -eq 0 && ! -f "${ENTRY_FILE}" ]]; then
  echo "error: entry file not found: ${ENTRY_FILE}" >&2
  exit 2
fi

run_cmd mkdir -p "${OUT_DIR}/headers"
run_cmd cp "${SCRIPT_DIR}/SalBridge.h" "${OUT_DIR}/headers/SalBridge.h"

case "${TARGET_MODE}" in
  device)
    compile_slice "arm64-apple-ios" "iphoneos" "-miphoneos-version-min"
    compile_metal_shaders "iphoneos" "${OUT_DIR}/iphoneos/default.metallib"
    ;;
  simulator)
    compile_slice "arm64-apple-ios-simulator" "iphonesimulator" "-mios-simulator-version-min"
    compile_metal_shaders "iphonesimulator" "${OUT_DIR}/iphonesimulator/default.metallib"
    ;;
  xcframework)
    compile_slice "arm64-apple-ios" "iphoneos" "-miphoneos-version-min"
    compile_slice "arm64-apple-ios-simulator" "iphonesimulator" "-mios-simulator-version-min"
    run_cmd rm -rf "${OUT_DIR}/SalApp.xcframework"
    run_cmd xcodebuild -create-xcframework \
      -library "${OUT_DIR}/iphoneos/libsal_app.a" -headers "${OUT_DIR}/headers" \
      -library "${OUT_DIR}/iphonesimulator/libsal_app.a" -headers "${OUT_DIR}/headers" \
      -output "${OUT_DIR}/SalApp.xcframework"
    sign_bundle "${OUT_DIR}/SalApp.xcframework"
    ;;
  app)
    compile_slice "arm64-apple-ios" "iphoneos" "-miphoneos-version-min"
    compile_metal_shaders "iphoneos" "${OUT_DIR}/iphoneos/default.metallib"
    APP_BUNDLE="${OUT_DIR}/${APP_NAME}.app"
    run_cmd mkdir -p "${APP_BUNDLE}/shaders"
    if [[ -f "${SCRIPT_DIR}/Info.plist" ]]; then
      run_cmd cp "${SCRIPT_DIR}/Info.plist" "${APP_BUNDLE}/Info.plist"
    fi
    if [[ -d "${SCRIPT_DIR}/shaders" ]]; then
      run_cmd cp -R "${SCRIPT_DIR}/shaders/." "${APP_BUNDLE}/shaders/"
    fi
    if [[ "$DRY_RUN" -eq 0 ]]; then
      SDK_PATH="$(xcrun --sdk iphoneos --show-sdk-path)"
    else
      SDK_PATH="/Applications/Xcode.app/Contents/Developer/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk"
    fi
    run_cmd xcrun --sdk iphoneos swiftc \
      -target "arm64-apple-ios${MIN_IOS_VERSION}" \
      -sdk "${SDK_PATH}" \
      -import-objc-header "${SCRIPT_DIR}/SalBridge.h" \
      "${SCRIPT_DIR}/SalMetalView.swift" \
      "${OUT_DIR}/iphoneos/libsal_app.a" \
      -framework UIKit -framework Metal -framework MetalKit -framework QuartzCore \
      -o "${APP_BUNDLE}/${APP_NAME}"
    sign_bundle "${APP_BUNDLE}"
    ;;
  *)
    echo "error: invalid --target mode: ${TARGET_MODE}" >&2
    exit 2
    ;;
esac

echo "iOS build complete (${TARGET_MODE}) for ${APP_NAME} (${BUNDLE_ID}) -> ${OUT_DIR}"
