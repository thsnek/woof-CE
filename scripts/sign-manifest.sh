#!/usr/bin/env bash
# Velqi OS Ed25519 Manifest Signing & Verification Tool (uses OpenSSL, zero external backend)
set -euo pipefail

CMD="${1:-}"
case "$CMD" in
    keygen)
        PRIV="${2:-velqi-release.key}"
        PUB="${3:-velqi-release.pub}"
        openssl genpkey -algorithm ED25519 -out "$PRIV"
        chmod 600 "$PRIV"
        openssl pkey -in "$PRIV" -pubout -out "$PUB"
        echo "Generated Ed25519 keypair: private=$PRIV public=$PUB"
        ;;
    sign)
        PRIV="$2"
        FILE="$3"
        SIG="${4:-${FILE}.sig}"
        openssl pkeyutl -sign -inkey "$PRIV" -rawin -in "$FILE" | base64 -w0 > "$SIG"
        echo "" >> "$SIG"
        echo "Signed $FILE -> $SIG"
        ;;
    verify)
        PUB="$2"
        FILE="$3"
        SIG="${4:-${FILE}.sig}"
        TMP_SIG="$(mktemp)"
        trap 'rm -f "$TMP_SIG"' EXIT
        base64 -d "$SIG" > "$TMP_SIG"
        openssl pkeyutl -verify -pubin -inkey "$PUB" -rawin -in "$FILE" -sigfile "$TMP_SIG"
        ;;
    *)
        echo "Usage:"
        echo "  $0 keygen [private.key] [public.pub]"
        echo "  $0 sign   <private.key> <file> [file.sig]"
        echo "  $0 verify <public.pub>  <file> [file.sig]"
        exit 1
        ;;
esac
