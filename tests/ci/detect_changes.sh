#!/usr/bin/env bash
set -euo pipefail

output_file="${GITHUB_OUTPUT:-/dev/stdout}"

if [[ "${EVENT_NAME:-}" != "pull_request" ]]; then
  echo "run_macos=true" >> "$output_file"
  exit 0
fi

base_sha="${BASE_SHA:-}"
head_sha="${HEAD_SHA:-}"

has_merge_base() {
  [[ -n "$base_sha" && -n "$head_sha" ]] \
    && git cat-file -e "${base_sha}^{commit}" 2>/dev/null \
    && git cat-file -e "${head_sha}^{commit}" 2>/dev/null \
    && git merge-base "$base_sha" "$head_sha" >/dev/null 2>&1
}

if [[ -n "$base_sha" && -n "$head_sha" ]] && ! has_merge_base; then
  # Never use --depth=1 here: truncating history destroys the merge base
  # and makes a docs-only PR look like it includes unrelated base-branch edits.
  if [[ "$(git rev-parse --is-shallow-repository 2>/dev/null || echo false)" == "true" ]]; then
    git fetch --no-tags --unshallow origin 2>/dev/null || true
  fi
  if ! has_merge_base; then
    git fetch --no-tags origin "$base_sha" "$head_sha" 2>/dev/null || true
  fi
  if ! has_merge_base; then
    for depth in 50 200; do
      git fetch --no-tags --deepen="$depth" origin 2>/dev/null || true
      git fetch --no-tags --deepen="$depth" origin "$base_sha" "$head_sha" 2>/dev/null || true
      if has_merge_base; then
        break
      fi
    done
  fi
  if ! has_merge_base; then
    git fetch --no-tags origin "+refs/heads/*:refs/remotes/origin/*" 2>/dev/null || true
  fi
fi

changed=""
if has_merge_base; then
  merge_base=$(git merge-base "$base_sha" "$head_sha")
  # --no-renames emits both old and new paths for moved/renamed files
  # (e.g. moving docs/patterns/01_tier0_bounds.sal -> docs/archive/).
  changed=$(git -c core.quotepath=false diff --name-only --no-renames "$merge_base" "$head_sha")
elif [[ -n "${PR_NUMBER:-}" && -n "${GITHUB_REPOSITORY:-}" ]] && command -v gh >/dev/null 2>&1; then
  changed=$(gh api --paginate "repos/${GITHUB_REPOSITORY}/pulls/${PR_NUMBER}/files" \
    --jq '.[] | .filename, (.previous_filename // empty)' 2>/dev/null || true)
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
