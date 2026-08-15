#!/usr/bin/env bash
#
# recon.sh - Bluetooth Classic reconnaissance with BlueZ
#
# AUTHORIZED EDUCATIONAL USE ONLY.
# Run only inside the RF Faraday cage, against devices the class owns.
#
# This maps to the RECON phase of a bluejacking/bluesnarfing exercise:
#   1. Bring up the local adapter            (prep your radio)
#   2. Inquiry scan for nearby devices       (who is in range?)
#   3. Resolve friendly names                (what are they?)
#   4. l2ping reachability                   (is the link alive?)
#   5. SDP service enumeration               (what can I talk to?)
#      -> highlight OBEX Object Push (bluejacking target)
#      -> highlight Phonebook Access  (bluesnarfing-relevant service)
#
# Usage:
#   ./recon.sh              # scan and enumerate everything found
#   ./recon.sh <TARGET_MAC> # skip scan, focus on one device
#
set -u

TARGET="${1:-}"
HCI="${HCI:-hci0}"   # override with: HCI=hci1 ./recon.sh

line() { printf '%s\n' "------------------------------------------------------------"; }
hdr()  { line; printf '== %s\n' "$1"; line; }

# --- Step 0: sanity check for BlueZ tooling -------------------------------
hdr "Step 0: Tooling check"
for tool in hciconfig hcitool l2ping sdptool; do
  if command -v "$tool" >/dev/null 2>&1; then
    printf '  [ok]   %s\n' "$tool"
  else
    printf '  [MISS] %s  (install: sudo apt install bluez bluez-tools)\n' "$tool"
  fi
done

# --- Step 1: bring up the local adapter -----------------------------------
# rfkill clears any soft/hard block; hciconfig powers the controller up.
# Conceptually: turn on YOUR radio before you can listen for others.
hdr "Step 1: Bring up adapter ($HCI)"
if command -v rfkill >/dev/null 2>&1; then
  echo "  + Unblocking bluetooth via rfkill"
  sudo rfkill unblock bluetooth || true
fi
echo "  + Powering up $HCI"
sudo hciconfig "$HCI" up 2>/dev/null || echo "  (could not bring up $HCI - check 'hciconfig -a')"
echo "  + Enabling inquiry+page scan (discoverable/connectable)"
sudo hciconfig "$HCI" piscan 2>/dev/null || true
echo
echo "  Local adapter status:"
hciconfig "$HCI" 2>/dev/null | sed 's/^/    /'

# --- Step 2: inquiry scan -------------------------------------------------
# An inquiry scan asks "who is discoverable nearby?" This is the classic
# device-discovery step. Modern phones are usually only discoverable while
# the Bluetooth settings screen is open - keep it open on the target.
if [ -z "$TARGET" ]; then
  hdr "Step 2: Inquiry scan (discovering nearby devices)"
  echo "  Tip: open the Bluetooth settings screen on the target so it is discoverable."
  echo
  echo "  --- hcitool scan ---"
  hcitool -i "$HCI" scan 2>/dev/null | sed 's/^/    /' || echo "    (hcitool scan failed)"
  echo
  echo "  --- bluetoothctl scan (10s) ---"
  if command -v bluetoothctl >/dev/null 2>&1; then
    {
      echo "power on"
      echo "scan on"
      sleep 10
      echo "devices"
      echo "scan off"
      echo "quit"
    } | bluetoothctl 2>/dev/null | grep -Ei 'Device|NEW' | sed 's/^/    /'
  fi
  echo
  echo "  Re-run with a MAC to focus:  ./recon.sh AA:BB:CC:DD:EE:FF"
  exit 0
fi

# --- From here on we focus on a single TARGET -----------------------------
hdr "Focused recon on target: $TARGET"

# --- Step 3: name resolution ----------------------------------------------
# Translate the MAC into the human-readable device name the owner set.
hdr "Step 3: Name resolution"
NAME="$(hcitool -i "$HCI" name "$TARGET" 2>/dev/null)"
if [ -n "$NAME" ]; then
  printf '  Device name: %s\n' "$NAME"
else
  echo "  Could not resolve name (device may be asleep or not discoverable)."
fi

# --- Step 4: l2ping reachability ------------------------------------------
# l2ping sends L2CAP echo requests - the Bluetooth equivalent of ICMP ping.
# Confirms the link layer is reachable before we try service-level attacks.
hdr "Step 4: l2ping reachability"
echo "  + Sending 5 L2CAP echo requests..."
sudo l2ping -i "$HCI" -c 5 "$TARGET" 2>&1 | sed 's/^/    /' \
  || echo "    (l2ping failed - target may reject pings or be out of range)"

# --- Step 5: SDP service enumeration --------------------------------------
# SDP (Service Discovery Protocol) lists the services a device offers and
# the RFCOMM channel each one lives on. This is the key recon step:
#   - OBEX Object Push  -> the channel we bluejack a vCard to
#   - Phonebook Access / OBEX File Transfer -> classic bluesnarfing surface
hdr "Step 5: SDP service enumeration"
echo "  --- Full service browse ---"
SDP_OUT="$(sdptool browse "$TARGET" 2>/dev/null)"
if [ -z "$SDP_OUT" ]; then
  echo "    (sdptool browse returned nothing - device may block SDP or be offline)"
else
  echo "$SDP_OUT" | sed 's/^/    /'
fi

echo
echo "  --- Highlight: OBEX Object Push (bluejacking target) ---"
OPP_CH="$(sdptool browse --uuid 0x1105 "$TARGET" 2>/dev/null \
          | grep -i 'Channel:' | grep -oE '[0-9]+' | head -n1)"
if [ -n "$OPP_CH" ]; then
  printf '    [FOUND] OBEX Object Push on RFCOMM channel %s\n' "$OPP_CH"
  printf '            Bluejack it with:  ./bluejack.sh %s\n' "$TARGET"
else
  echo "    [none]  No OBEX Object Push advertised (bluejacking likely unavailable)."
fi

echo
echo "  --- Highlight: Phonebook Access / OBEX File Transfer (bluesnarf surface) ---"
PBAP_CH="$(sdptool browse --uuid 0x112f "$TARGET" 2>/dev/null \
           | grep -i 'Channel:' | grep -oE '[0-9]+' | head -n1)"
FTP_CH="$(sdptool browse --uuid 0x1106 "$TARGET" 2>/dev/null \
          | grep -i 'Channel:' | grep -oE '[0-9]+' | head -n1)"
[ -n "$PBAP_CH" ] && printf '    [FOUND] Phonebook Access (PBAP) on channel %s\n' "$PBAP_CH" \
                  || echo "    [none]  No Phonebook Access advertised."
[ -n "$FTP_CH" ]  && printf '    [FOUND] OBEX File Transfer (FTP) on channel %s\n' "$FTP_CH" \
                  || echo "    [none]  No OBEX File Transfer advertised."
echo
echo "  NOTE: Even when these services appear, modern phones require pairing +"
echo "        explicit authorization, so classic bluesnarfing will NOT succeed."
echo "        See README.md for why."

hdr "Recon complete"
echo "  Next step: if OBEX Object Push was found, run ./bluejack.sh $TARGET"
