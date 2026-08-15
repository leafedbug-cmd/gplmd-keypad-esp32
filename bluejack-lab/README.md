# BlueZ Laptop Fallback Kit — Bluejacking Lab

A self-contained, reliable **Linux + BlueZ** fallback for the Bluetooth
bluejacking/bluesnarfing lab, in case the ESP32 OBEX client is flaky.

> **The ESP32 rig is the primary tool for this lab.** This BlueZ kit exists
> only as a known-good fallback path so the demo never dies on stage.

---

## Authorized-use scope (read first)

This kit is for **authorized educational use only**:

- Run it **only inside the RF Faraday cage** used by the University of Arizona
  security class, so no signals leave the room.
- Target **only devices the students/instructors own** and have brought in for
  the lab.
- **No third-party, public, or non-consenting devices, ever.**

Bluejacking here means **pushing a harmless demo contact card** to a device you
own. It does not read or exfiltrate anything from the target.

---

## Required packages

```bash
sudo apt update
sudo apt install bluez bluez-tools obexftp ussp-push
```

| Package       | Provides                                              |
|---------------|-------------------------------------------------------|
| `bluez`       | `hciconfig`, `hcitool`, `l2ping`, `sdptool`, `bluetoothctl` |
| `bluez-tools` | `bluetooth-sendto` (OBEX push via the BlueZ agent)    |
| `obexftp`     | `obexftp` (primary OBEX Object Push client)           |
| `ussp-push`   | `ussp-push` (secondary OBEX push client)              |

---

## Find your adapter

```bash
hciconfig -a          # list local Bluetooth controllers (hci0, hci1, ...)
rfkill list bluetooth # confirm it is not soft/hard blocked
```

If your adapter is not `hci0`, every script honors an env override:

```bash
HCI=hci1 ./recon.sh
```

---

## Step-by-step demo flow

1. **Recon — discover devices**
   ```bash
   ./recon.sh
   ```
   Brings up the adapter, runs an inquiry scan, and lists nearby discoverable
   devices. (Keep the target's Bluetooth settings screen open so it is
   discoverable.)

2. **Recon — focus on one target**
   ```bash
   ./recon.sh AA:BB:CC:DD:EE:FF
   ```
   Resolves the device name, `l2ping`s it for reachability, and enumerates SDP
   services. It explicitly highlights:
   - **OBEX Object Push** (the bluejacking target channel)
   - **Phonebook Access / OBEX File Transfer** (the classic bluesnarf surface)

3. **Identify OPP** — confirm recon reported
   `[FOUND] OBEX Object Push on RFCOMM channel N`.

4. **Bluejack — push the demo vCard**
   ```bash
   ./bluejack.sh AA:BB:CC:DD:EE:FF
   ```
   Auto-detects the OPP channel and tries `obexftp` -> `ussp-push` ->
   `bluetooth-sendto`. On success the target prompts to **accept** the incoming
   `payload.vcf` contact.

---

## Files in this kit

| File          | Purpose                                                        |
|---------------|----------------------------------------------------------------|
| `payload.vcf` | Harmless demo vCard 2.1 ("you've been bluejacked — authorized lab"). |
| `recon.sh`    | Bluetooth Classic recon: adapter up, scan, name, l2ping, SDP.  |
| `bluejack.sh` | OBEX Object Push of `payload.vcf` with multi-tool fallback.     |
| `README.md`   | This file.                                                     |

---

## What is bluesnarfing, and why does it (correctly) fail today?

**Bluesnarfing** is the *theft* of data (contacts, calendar, messages) from a
device over Bluetooth — going beyond bluejacking's harmless push to actually
**pull** information off the target.

It worked in the **early-2000s** because some phones implemented **OBEX File
Transfer / Phonebook Access without authentication**: an attacker could connect
and `GET` files like the phonebook with **no pairing and no user approval**.

On **modern phones this generally fails**, by design:

- OBEX/PBAP/FTP services now require **pairing and explicit authorization**
  before any data transfer.
- Devices are **non-discoverable** unless the Bluetooth settings screen is open.
- Modern BlueZ/Android/iOS stacks enforce **per-service access control** and
  **bonded-link encryption**.

So in this lab you should expect **bluejacking to work** (a push the user can
accept) while **bluesnarfing does not** — that contrast *is* the lesson: the
legacy vulnerability has been closed by mandatory pairing and authorization.

---

## Safety reminders

- Do not run any of this outside the RF cage.
- Do not target devices you do not own.
- These scripts only **push** a benign vCard and **read service advertisements**
  — they do not attempt unauthorized data extraction.
