#!/usr/bin/env bash
# Build a Developer ID signed, notarized and stapled tag release in a temporary keychain.
set -euo pipefail

: "${MACOS_SIGNING_P12:?Developer ID certificate required}"
: "${MACOS_SIGNING_PASSWORD:?Developer ID certificate password required}"
: "${MACOS_SIGNING_IDENTITY:?Developer ID signing identity required}"
: "${APPLE_NOTARY_KEY:?App Store Connect API key required}"
: "${APPLE_NOTARY_KEY_ID:?App Store Connect API key ID required}"
: "${APPLE_NOTARY_ISSUER:?App Store Connect issuer required}"

key_dir=$(mktemp -d)
keychain="$key_dir/retroz.keychain-db"
key_password=$(openssl rand -hex 32)
trap 'security delete-keychain "$keychain" >/dev/null 2>&1 || true; rm -f "$key_dir/signing.p12" "$key_dir/notary.p8"; rmdir "$key_dir" 2>/dev/null || true' EXIT
(
    umask 077
    printf '%s' "$MACOS_SIGNING_P12" | base64 -D > "$key_dir/signing.p12"
    printf '%s' "$APPLE_NOTARY_KEY" | base64 -D > "$key_dir/notary.p8"
)
security create-keychain -p "$key_password" "$keychain"
security unlock-keychain -p "$key_password" "$keychain"
security import "$key_dir/signing.p12" -k "$keychain" -P "$MACOS_SIGNING_PASSWORD" -T /usr/bin/codesign
security set-key-partition-list -S apple-tool:,apple: -s -k "$key_password" "$keychain" >/dev/null
xcrun notarytool store-credentials retroz-release --keychain "$keychain" \
    --key "$key_dir/notary.p8" --key-id "$APPLE_NOTARY_KEY_ID" --issuer "$APPLE_NOTARY_ISSUER"

export RETROZ_SIGN_IDENTITY="$MACOS_SIGNING_IDENTITY"
export RETROZ_SIGN_KEYCHAIN="$keychain"
export RETROZ_NOTARY_PROFILE=retroz-release
export SKIP_BUNDLED_CORES=1
"$(dirname "$0")/package.sh" "$@"
