#!/usr/bin/env bash
set -euo pipefail

# Event-only scanbd button handler for scan-app.
# Writes a lightweight 0660 event file to the spool and exits immediately
# so scanbd releases the USB device without invoking Python or scanning here.

EVENTS_DIR="${SCAN_APP_EVENTS_DIR:-/var/spool/scan-to-paperless/events}"
ACTION="${SCANBD_ACTION:-}"
ACTION="${ACTION,,}"

case "$ACTION" in
    auto|pdf|finish)
        ;;
    *)
        # Ignore copy, send, or unknown actions.
        exit 0
        ;;
esac

umask 0007
mkdir -p "$EVENTS_DIR"

LOCK_FILE="${EVENTS_DIR}/.debounce.lock"
STAMP_FILE="${EVENTS_DIR}/.last-event-ms"

exec 9>"$LOCK_FILE"
flock -x 9

NOW_MS="$(date +%s%3N)"
if [[ -f "$STAMP_FILE" ]]; then
    LAST_MS="$(cat "$STAMP_FILE" 2>/dev/null || echo 0)"
    if [[ "$LAST_MS" =~ ^[0-9]+$ ]] && (( NOW_MS - LAST_MS < 1000 )); then
        exit 0
    fi
fi

printf '%s\n' "$NOW_MS" > "$STAMP_FILE"

NOW_NS="$(date +%s%N)"
TMP_FILE="${EVENTS_DIR}/.${NOW_NS}-$$-${ACTION}.tmp"
OUT_FILE="${EVENTS_DIR}/${NOW_NS}-$$-${ACTION}.event"

printf 'action=%s\ntimestamp_ms=%s\n' "$ACTION" "$NOW_MS" > "$TMP_FILE"
chmod 0660 "$TMP_FILE"
mv -f "$TMP_FILE" "$OUT_FILE"
