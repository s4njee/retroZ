#!/usr/bin/env bash
set -euo pipefail

fail() {
  printf 'Windows release: %s\n' "$*" >&2
  exit 1
}

[[ $# == 4 ]] || fail 'Expected a release tag, Package run ID, qualified ZIP SHA-256 and offline test records.'
: "${GH_REPO:?Set GH_REPO to owner/repository}"
tag=$1
run_id=$2
qualified_sha=${3,,}
qualification=$4
[[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?$ ]] || fail 'Use a version or release candidate tag.'
[[ $run_id =~ ^[1-9][0-9]*$ ]] || fail 'Use the numeric Package workflow run ID.'
[[ $qualified_sha =~ ^[0-9a-f]{64}$ ]] || fail 'Use a SHA-256 digest with 64 hexadecimal digits.'

# Peel annotated tags so the release ref is compared with the commit built by the workflow.
tag_object=$(gh api "repos/$GH_REPO/git/ref/tags/$tag" --jq .object)
while [[ $(jq -r .type <<< "$tag_object") == tag ]]; do
  tag_object=$(gh api "repos/$GH_REPO/git/tags/$(jq -r .sha <<< "$tag_object")" --jq .object)
done
[[ $(jq -r .type <<< "$tag_object") == commit ]] || fail 'The release tag does not reference a commit.'
tag_commit=$(jq -r .sha <<< "$tag_object")

if ! jq -es --arg tag "$tag" --arg run "$run_id" --arg commit "$tag_commit" --arg sha "$qualified_sha" '
  def recorded: type == "string" and test("\\S");
  length == 1 and (.[0] |
    type == "array" and length == 2 and
    (map(.windows) | sort) == [10, 11] and
    (map(.game_sha256) | unique | length) == 1 and
    all(.[];
      .tag == $tag and .package_run == $run and .source_commit == $commit and .zip_sha256 == $sha and
      .architecture == "x64" and .standard_user == true and .offline == true and .clean_install == true and
      (.edition | recorded) and (.build | type == "number" and . == floor and . >= 10240) and
      (if .windows == 10 then .build < 22000 else .build >= 22000 end) and
      (.graphics | type == "array" and length > 0 and all(.[]; (.gpu | recorded) and (.driver | recorded))) and
      (.refresh_hz | type == "number" and . > 0) and (.controller | recorded) and
      (.game | recorded) and (.game_sha256 | type == "string" and test("^[0-9a-f]{64}$")) and
      (.mesen_sha256 | type == "string" and test("^[0-9a-f]{64}$")) and
      (.recorded_utc | recorded) and
      (.checks | .launcher == "passed" and .first_move == "passed" and .pause_resume == "passed" and
        .controller == "passed" and .save_reload == "passed" and
        (.upgrade == "passed" or (.upgrade == "unavailable" and (.upgrade_note | recorded))))
    ))
' < "$qualification" >/dev/null; then
  fail 'Provide passing offline records for clean Windows 10 and 11 x64 machines that match the tag, Package run and exact ZIP.'
fi

run=$(gh api "repos/$GH_REPO/actions/runs/$run_id")
if ! jq -e --arg commit "$tag_commit" --arg repo "$GH_REPO" '
  (.path | split("@")[0]) == ".github/workflows/package.yml" and
  (.event == "push" or .event == "workflow_dispatch") and
  .head_repository.full_name == $repo and .head_sha == $commit and .conclusion == "success"
' <<< "$run" >/dev/null; then
  fail 'The run must be a successful Package run for the tagged commit in this repository.'
fi
# A partial rerun can reuse a smoke job from an earlier attempt. Use the latest
# execution of that job, and use its receipt to select the ZIP it actually tested.
smoke_attempt=$(gh api --paginate "repos/$GH_REPO/actions/runs/$run_id/jobs?filter=all&per_page=100" \
  --jq '.jobs[] | select(.name == "Test the extracted Windows ZIP") | {conclusion, run_attempt}' |
  jq -ers 'sort_by(.run_attempt) | last | select(.conclusion == "success") | .run_attempt') ||
  fail 'The extracted Windows ZIP must pass its workflow smoke checks.'
[[ $smoke_attempt =~ ^[1-9][0-9]*$ ]] || fail 'The Windows smoke job must identify its run attempt.'

archive="retroZ-${tag#v}-windows-x64.zip"
checksum="$archive.sha256"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
gh run download "$run_id" --name "windows-x64-smoke-logs-$smoke_attempt" --dir "$work/smoke"
[[ -f $work/smoke/package-artifact.txt ]] || fail 'The Windows smoke job must identify the ZIP artifact it tested.'
package_artifact=$(tr -d '\r' < "$work/smoke/package-artifact.txt")
if [[ ! $package_artifact =~ ^windows-x64-([1-9][0-9]*)$ ]] || (( BASH_REMATCH[1] > smoke_attempt )); then
  fail 'The Windows smoke job must identify the ZIP artifact it tested.'
fi
gh run download "$run_id" --name "$package_artifact" --dir "$work/candidate"

verify_zip() (
  cd "$1"
  [[ -f $archive && -f $checksum ]] || fail "The ZIP and checksum for $tag are required."
  local -a lines=()
  mapfile -t lines < "$checksum"
  if (( ${#lines[@]} != 1 )) || [[ ${lines[0]%$'\r'} != "$qualified_sha  $archive" ]]; then
    fail 'The checksum must identify the qualified ZIP and its exact file name.'
  fi
  sha256sum --check "$checksum"
)
verify_zip "$work/candidate"
bash "$(dirname "${BASH_SOURCE[0]}")/verify-smoke-receipt.sh" \
  "$work/smoke/candidate.log" "$work/candidate/$archive" "${tag#v}"
mesen=$(tr -d '\r' < "$work/smoke/candidate.log" | sed -n 's/^Mesen SHA-256 //p')
if [[ ! $mesen =~ ^[0-9a-f]{64}$ ]] ||
   ! jq -e --arg sha "$mesen" 'all(.[]; .mesen_sha256 == $sha)' "$qualification" >/dev/null; then
  fail 'The offline records must use the Mesen DLL verified by the Windows smoke job.'
fi

# A retry can finish a partial upload, but must never replace a different release asset.
release_assets=$(gh release view "$tag" --json assets --jq '.assets[].name')
missing=()
for asset in "$archive" "$checksum"; do
  if grep -Fxq "$asset" <<< "$release_assets"; then
    gh release download "$tag" --pattern "$asset" --dir "$work/existing"
    cmp -s "$work/candidate/$asset" "$work/existing/$asset" || fail "$asset already exists with different bytes."
  else
    missing+=("$work/candidate/$asset")
  fi
done
if (( ${#missing[@]} > 0 )); then
  gh release upload "$tag" "${missing[@]}"
fi

gh release download "$tag" --pattern "$archive" --pattern "$checksum" --dir "$work/published"
verify_zip "$work/published"
printf 'Verified published %s from Package run %s.\n' "$archive" "$run_id"
