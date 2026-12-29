#!/usr/bin/env bash
set -euo pipefail

fail() {
  printf 'Windows release: %s\n' "$*" >&2
  exit 1
}

[[ $# == 2 || $# == 3 ]] || fail 'Expected a smoke test receipt, candidate ZIP and optional release version.'
[[ -f $1 ]] || fail 'The smoke test receipt is missing.'
receipt=$(tr -d '\r' < "$1")
archive=${2##*/}
actual_sha=$(sha256sum < "$2")
actual_sha=${actual_sha%% *}

one_line() {
  [[ $(grep -Fxc -- "$1" <<< "$receipt") == 1 ]]
}

if ! one_line "Archive $archive" || ! one_line "SHA-256 $actual_sha"; then
  fail 'The smoke test receipt does not match the qualified ZIP.'
fi
if [[ $(grep -c '^Version ' <<< "$receipt") != 1 ]] ||
   ! grep -Eq '^Version [0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?$' <<< "$receipt" ||
   { [[ $# == 3 ]] && ! one_line "Version $3"; }; then
  fail 'The smoke test receipt does not verify the exact release version.'
fi
if [[ ${receipt##*$'\n'} != 'Result passed' ]] || ! one_line 'Result passed' ||
   grep -Eq '^(Failed:|Result failed)' <<< "$receipt"; then
  fail 'The smoke test receipt must record a completed passing run.'
fi

checks=(zip-checksum package-contents core-inventory executable-version headless-games
        windowed-opengl bundled-shader shader-fallback library-stills portable-relocation default-profile)
if [[ $# == 3 ]]; then
  checks+=(core-free uninstalled-core)
  if [[ $3 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    checks+=(authenticode)
  fi
fi
for check in "${checks[@]}"; do
  if ! grep -Eq "^Passed $check: " <<< "$receipt" ||
     [[ $(grep -Ec "^(Passed|Skipped|Unavailable) $check: " <<< "$receipt") != 1 ]]; then
    fail "The smoke test receipt must show that $check passed."
  fi
done

printf 'Verified the smoke test receipt for %s.\n' "$archive"
