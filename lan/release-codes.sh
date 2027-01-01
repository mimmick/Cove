# Public join service used in the last working Android releases.
CODES_URL=${CODES_URL:-https://cove-codes.the-lineup.workers.dev}
if [[ ! "$CODES_URL" =~ ^https://[A-Za-z0-9.-]+$ || ${#CODES_URL} -ge 128 ]]; then
    echo "Expected an HTTPS join-code service hostname" >&2
    exit 1
fi
verify_join_service() {
    LC_ALL=C grep -aFq -- "$CODES_URL" "$1" || {
        echo "Missing join-code service in $1" >&2
        exit 1
    }
    echo "Join-code service verified in $1"
}
