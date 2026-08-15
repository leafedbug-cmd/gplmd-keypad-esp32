#!/usr/bin/env bash
#
# bluejack.sh - OBEX Object Push of a harmless demo vCard (bluejacking)
#
# AUTHORIZED EDUCATIONAL USE ONLY.
# Run only inside the RF Faraday cage, against devices the class owns.
#
# Bluejacking = pushing an unsolicited contact/message to a device over the
# OBEX Object Push Profile (OPP). It is a PUSH only - it never reads data
# off the target (that would be bluesnarfing). The target user still has to
# accept the incoming object on a modern phone.
#
# Strategy:
#   1. Auto-detect the OPP RFCOMM channel via sdptool (UUID 0x1105).
#   2. Try obexftp        (push by channel)
#   3. Fall back to ussp-push
#   4. Fall back to bluetooth-sendto (GUI/agent-based, from bluez-tools)
#
# Usage:
#   ./bluejack.sh <TARGET_MAC>
#
set -u

TARGET="${1:-}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PAYLOAD="${PAYLOAD:-$SCRIPT_DIR/payload.vcf}"

if [ -z "$TARGET" ]; then
  echo "Usage: ./bluejack.sh <TARGET_MAC>"
  echo "Example: ./bluejack.sh AA:BB:CC:DD:EE:FF"
  exit 1
fi

if [ ! -f "$PAYLOAD" ]; then
  echo "[!] Payload not found: $PAYLOAD"
  exit 1
fi

echo "============================================================"
echo " Bluejacking $TARGET"
echo " Payload: $PAYLOAD"
echo "============================================================"

# --- Step 1: auto-detect OBEX Object Push channel -------------------------
echo "[*] Discovering OBEX Object Push (OPP) channel via SDP..."
CHANNEL="$(sdptool browse --uuid 0x1105 "$TARGET" 2>/dev/null \
           | grep -i 'Channel:' | grep -oE '[0-9]+' | head -n1)"

if [ -z "$CHANNEL" ]; then
  echo "[!] No OPP channel advertised by SDP. Falling back to channel 9 (common default)."
  echo "    (If this fails, run ./recon.sh $TARGET to inspect services.)"
  CHANNEL=9
else
  echo "[+] OPP found on RFCOMM channel $CHANNEL"
fi

push_obexftp() {
  command -v obexftp >/dev/null 2>&1 || return 127
  echo "[*] Attempt 1: obexftp (channel $CHANNEL)"
  obexftp --nopath --noconn --uuid none \
          --bluetooth "$TARGET" --channel "$CHANNEL" \
          --put "$PAYLOAD"
}

push_ussp() {
  command -v ussp-push >/dev/null 2>&1 || return 127
  echo "[*] Attempt 2: ussp-push (channel $CHANNEL)"
  # ussp-push wants: <mac>@<channel> <localfile> <remotename>
  ussp-push "$TARGET@$CHANNEL" "$PAYLOAD" "$(basename "$PAYLOAD")"
}

push_sendto() {
  command -v bluetooth-sendto >/dev/null 2>&1 || return 127
  echo "[*] Attempt 3: bluetooth-sendto (uses the BlueZ OBEX agent)"
  bluetooth-sendto --device="$TARGET" "$PAYLOAD"
}

# --- Step 2: try each pusher in order -------------------------------------
for fn in push_obexftp push_ussp push_sendto; do
  "$fn"
  rc=$?
  if [ "$rc" -eq 0 ]; then
    echo
    echo "[+] SUCCESS via ${fn#push_}. Check the target - it should prompt to accept the vCard."
    exit 0
  elif [ "$rc" -eq 127 ]; then
    echo "    (${fn#push_} not installed - skipping)"
  else
    echo "    (${fn#push_} failed with code $rc - trying next method)"
  fi
done

echo
echo "[!] All push methods failed."
echo "    Checklist:"
echo "      - Is the target's Bluetooth screen open / discoverable?"
echo "      - Did you run recon first?   ./recon.sh $TARGET"
echo "      - Install pushers:  sudo apt install obexftp ussp-push bluez-tools"
echo "      - Some phones require accepting/pairing before OPP is allowed."
exit 1
