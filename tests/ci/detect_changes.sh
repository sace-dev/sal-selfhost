#!/usr/bin/env bash
set -euo pipefail

output_file="${GITHUB_OUTPUT:-/dev/stdout}"

if [[ "${EVENT_NAME:-}" != "pull_request" ]]; then
  echo "run_macos=true" >> "$output_file"
  exit 0
fi

base_sha="${BASE_SHA:-}"
head_sha="${HEAD_SHA:-}"

if [[ -n "$base_sha" && -n "$head_sha" ]]; then
  git fetch --no-tags --depth=1 origin "$base_sha" "$head_sha" 2>/dev/null || true
fi

changed=""
if [[ -n "$base_sha" && -n "$head_sha" ]] \
    && git cat-file -e "${base_sha}^{commit}" 2>/dev/null \
    && git cat-file -e "${head_sha}^{commit}" 2>/dev/null; then
  changed=$(git diff --name-only "${base_sha}...${head_sha}" 2>/dev/null || git diff --name-only "$base_sha" "$head_sha")
fi

echo "Changed files:"
echo "$changed"

if [[ -z "$changed" ]]; then
  echo "run_macos=true" >> "$output_file"
  exit 0
fi

# Skip macos-verify only on pure-docs / pure-proofs PRs
# (still run when docs/patterns/*.sal changes since macos-verify checks them).
run_macos=false
while IFS= read -r file; do
  [[ -z "$file" ]] && continue
  case "$file" in
    docs/patterns/*.sal)
      run_macos=true
      break
      ;;
    docs/*|proofs/*|*.md|LICENSE)
      ;;
    *)
      run_macos=true
      break
      ;;
  esac
done <<< "$changed"

echo "run_macos=${run_macos}" >> "$output_file"
