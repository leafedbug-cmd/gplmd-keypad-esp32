# Bluetooth Classic Bluejack / Bluesnarf Lab — Operator Guide

Two-board ESP32 rig (GPLMD keypad + BR/EDR radio engine).

---

## 1. Authorized use / scope

> **AUTHORIZED EDUCATIONAL USE ONLY.**
>
> This rig is for a University of Arizona security class exercise, run
> **inside an RF Faraday cage** against **target devices that you own and
> have brought into the cage for this purpose**.
>
> Do **not** run inquiry, SDP enumeration, or OBEX push against any device
> you do not own or do not have written authorization to test. Bluetooth
> inquiry and OBEX push are radio operations that reach every discoverable
> device in range — the Faraday cage is what keeps this exercise legal and
> contained. If the cage door is open, **power the radio board down.**
>
> Bring the cage up, confirm the door seal, power on, and only then begin.

---

## 2. The rig — two planes

```
            CONTROL / UI PLANE                      RADIO PLANE
       ESP32-WROOM-32UE (Arduino)            ESP32-WROOM-32UE (ESP-IDF)
        "primary" / keypad board              "secondary" / BT engine
   +-----------------------------+        +------------------------------+
   |  GPLMD 10-button keypad     |        |  Bluetooth Classic (BR/EDR)  |
   |  WS2812B RGB LED  (GPIO2)   |        |  GAP inquiry / SDP / OBEX    |
   |                             |        |  WS2812B RGB LED  (GPIO2)    |
   |        TX2  GPIO17 >>--------------------->> GPIO16  RX2            |
   |        RX2  GPIO16 <<--------------------<< GPIO17  TX2            |
   |        GND  o------------------ common GND ------------------o GND  |
   |                             |        |                              |
   |  USB  /dev/ttyUSB0          |        |  USB  /dev/ttyUSB1           |
   |  (OPERATOR CONSOLE)         |        |  (engine logs only)          |
   +--------------|--------------+        +---------------|--------------+
                  |                                       |
            laptop USB                              laptop USB
   (you read/drive everything here)        (optional: raw IDF logs)
```

UART bridge: **crossover** on UART2 / `Serial2`, **115200 8N1**, no flow control.

| Signal | Primary (Arduino) | Secondary (ESP-IDF) |
|--------|-------------------|---------------------|
| TX     | GPIO17  ───────►  | GPIO16 (RX)         |
| RX     | GPIO16  ◄───────  | GPIO17 (TX)         |
| GND    | common            | common              |

- Primary sends keypresses to the secondary as `P:NAME` / `R:NAME`.
- Secondary sends telemetry back, each line prefixed `>`.
- The primary mirrors every secondary line to the USB console as `[B] >...`,
  so **you only need /dev/ttyUSB0 to run the lab.**

---

## 3. Open the operator console

Plug the **primary** board's USB into the laptop. The console is
`/dev/ttyUSB0` at `115200`.

Preferred (PlatformIO monitor — **needs a real TTY / interactive terminal**):

```bash
pio device monitor --port /dev/ttyUSB0 --baud 115200
```

If you have no TTY (CI, piped shell, tmux weirdness), use a pyserial
one-liner instead:

```bash
python3 -c "import serial; s=serial.Serial('/dev/ttyUSB0',115200); [print(s.readline().decode('utf-8','replace'),end='') for _ in iter(int,1)]"
```

Or the bundled pyserial miniterm (also works without pio):

```bash
python3 -m serial.tools.miniterm /dev/ttyUSB0 115200
```

You do not type commands here — you drive the rig with the **keypad**. The
console is purely for reading `BTN:` echoes and `[B] >...` telemetry.

---

## 4. Keypad → mode map

The engine has four modes that cycle: `IDLE → INQUIRY → SDP → OBEX → IDLE`.
Button names are the literal strings from `src/keypad.h`.

| Button   | Action                                                        |
|----------|---------------------------------------------------------------|
| **MENU** | Next mode (advance IDLE→INQUIRY→SDP→OBEX→IDLE)                 |
| **SETUP**| Previous mode (step backward through the cycle)               |
| **PLAY/P** | Execute the current mode (scan / enumerate / push)          |
| **STOP** | Abort: cancel any discovery and force mode back to IDLE      |
| **UP**   | Move target cursor up in the discovered-device list          |
| **DOWN** | Move target cursor down in the discovered-device list        |

LED color cues (mode is sticky; keypresses flash briefly):

| State / press | Color  |
|---------------|--------|
| IDLE          | off    |
| INQUIRY       | blue   |
| SDP           | purple |
| OBEX          | red    |
| PLAY/P press  | green flash |
| STOP press    | red flash   |
| UP/DOWN press | white flash |

> Note: the keypad also has PREV / NEXT / LEFT / RIGHT buttons, but the radio
> engine only acts on MENU, SETUP, PLAY/P, STOP, UP, and DOWN. Other keys just
> flash the LED.

---

## 5. Demo script (start to bluejack)

1. **Cage up, power up.** Close the Faraday cage, power both boards. The
   secondary boots its BR/EDR engine; within a second or two you should see:
   ```
   [B] >LOG BT classic engine ready (GPLMD-NET-SCANNER)
   [B] >MODE IDLE
   ```

2. **Open the console** (Section 3). Confirm `BTN:` lines appear when you tap
   any key — that proves the UART bridge is alive.

3. **MENU → INQUIRY.** Press **MENU** once. Console shows:
   ```
   [B] >MODE INQUIRY
   ```
   LED on both boards turns blue.

4. **PLAY/P → scan.** Press **PLAY/P**. The engine runs a ~10s general
   inquiry window. Watch discovered devices stream in:
   ```
   [B] >LOG inquiry triggered
   [B] >DEV 0 AA:BB:CC:11:22:33 rssi=-52 cod=0x5a020c MyPhone *NEW*
   [B] >DEV 1 AA:BB:CC:44:55:66 rssi=-71 cod=0x240404 Earbuds *NEW*
   [B] >LOG inquiry window done (2 devices known)
   ```
   In INQUIRY mode the engine keeps sweeping; press **PLAY/P** again to
   re-trigger if you need more passes. `*NEW*` marks first-seen devices.

5. **UP / DOWN → select a target.** Move the cursor to your own target
   device by its index. Each move confirms the selection:
   ```
   [B] >SEL 0 AA:BB:CC:11:22:33 MyPhone
   ```
   The index in `>SEL` is what the next SDP query will use.

6. **MENU → SDP.** Press **MENU** to advance to SDP:
   ```
   [B] >MODE SDP
   ```
   LED turns purple.

7. **PLAY/P → enumerate services.** Press **PLAY/P**. The engine runs an SDP
   query against the selected target and prints its service records:
   ```
   [B] >LOG SDP querying AA:BB:CC:11:22:33 ...
   [B] >SVC AA:BB:CC:11:22:33 count=4
   [B] >SVC   0x1105 OBEX-ObjectPush
   [B] >SVC   0x110A AudioSource
   [B] >SVC   0x112F PhonebookAccess-PSE
   [B] >SVC   0x1132 MessageAccess-MAS
   ```
   **Read the recon payoff:**
   - `0x1105 OBEX-ObjectPush` present → this device can be **bluejacked**
     (unsolicited OBEX push).
   - `0x112F PhonebookAccess-PSE` present → this is the classic
     **bluesnarf** target (PBAP phonebook pull).

   If the target picker was wrong you'll instead see
   `>LOG no target selected (run INQUIRY first, UP/DOWN to pick)` — go back to
   step 5.

8. **MENU → OBEX.** Press **MENU** to advance to OBEX:
   ```
   [B] >MODE OBEX
   ```
   LED turns red.

9. **PLAY/P → bluejack.** Press **PLAY/P** to launch the OBEX Object Push
   against the selected target.

   > **Current firmware state:** the on-device OBEX push (Phase 2) is not yet
   > wired, so PLAY/P in OBEX mode emits:
   > ```
   > [B] >OBEX Phase 2 not wired on-device yet — use BlueZ fallback (obexftp/ussp-push)
   > ```
   > For the live bluejack, fall back to a laptop BlueZ tool against the MAC
   > you confirmed in step 7, e.g.:
   > ```bash
   > # OBEX Object Push of a vCard / message to the target (channel from SDP)
   > obexftp -b AA:BB:CC:11:22:33 -B <opp_channel> -p bluejack.vcf
   > # or
   > ussp-push AA:BB:CC:11:22:33@<opp_channel> bluejack.vcf bluejack.vcf
   > ```
   > The keypad rig is the **recon + targeting console**; the push itself is
   > completed from the host until Phase 2 lands.

10. **STOP to reset.** Press **STOP** at any time to cancel and drop back to
    IDLE (`[B] >MODE IDLE`). Open the cage only after the radio is idle/off.

---

## 6. Telemetry line legend

Every engine line arrives at the console as `[B] >` + the body below.

| Line form                                             | Meaning |
|-------------------------------------------------------|---------|
| `>MODE <name>`                                        | Current mode changed: IDLE / INQUIRY / SDP / OBEX. |
| `>LOG <text>`                                         | Free-text status / progress message. |
| `>DEV <idx> <mac> rssi=<n> cod=0x<hex> <name> [*NEW*]`| A device found during inquiry. `idx` = list index (use with UP/DOWN/SEL), `cod` = Class of Device, `*NEW*` = first time seen. |
| `>SEL <idx> <mac> <name>`                             | Confirms the currently selected target after UP/DOWN. |
| `>SVC <mac> count=<n>`                                | SDP query succeeded; `n` service records follow. |
| `>SVC   0x<UUID> <svcname>`                           | One SDP service (indented). Watch for `0x1105 OBEX-ObjectPush` and `0x112F PhonebookAccess-PSE`. |
| `>SVC <mac> FAILED (status=<n>)`                      | SDP query failed (target refused / out of range / not pageable). |
| `>OBEX <text>`                                        | OBEX push status (currently the Phase-2 fallback notice). |
| `BTN: <name>` / `REL: <name>`                         | Local echo from the primary board (no `[B]` prefix) — confirms your keypress registered. |

---

## 7. Troubleshooting

**Boot-loop / `abort()` on the radio board, no `>LOG BT classic engine ready`.**
This is the gotcha we hit. The ESP32 BT controller defaulted to
`CONFIG_BTDM_CTRL_MODE_BLE_ONLY`. With BLE-only set,
`esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT)` fails with
`ESP_ERR_INVALID_ARG (0x102)`, the `ESP_ERROR_CHECK` in `bt_scan_task`
aborts, and the chip boot-loops.
**Fix:** force BR/EDR in `sdkconfig.defaults`:
```
CONFIG_BTDM_CTRL_MODE_BR_EDR_ONLY=y
```
(remove `CONFIG_BTDM_CTRL_MODE_BLE_ONLY` / `..._BTDM` if present), then
delete the stale `sdkconfig`, rebuild, and re-flash so the default is picked
up. After the fix the engine should print `>LOG BT classic engine ready`.

**Wrong chip — nothing works no matter what.**
This lab requires **Bluetooth Classic (BR/EDR)**. The **ESP32-S3 and ESP32-C3
variants do NOT have BR/EDR** (they're BLE-only) and **cannot run this lab.**
Use only the plain **ESP32-WROOM** (the -32 / -32UE classic ESP32). If you're
on an S3/C3, the controller simply has no Classic radio and the engine will
never come up.

**No `[B] >...` lines on the console, but `BTN:` echoes work.**
The UART bridge is one-directional in that case. Check the **crossover**:
primary TX `GPIO17` → secondary RX `GPIO16`, and secondary TX `GPIO17` →
primary RX `GPIO16`. A straight-through (TX→TX) wiring gives you exactly this
symptom. Confirm **common GND** between the boards.

**No `BTN:` echoes at all when pressing keys.**
Wrong serial port or the primary isn't powered/flashed. Confirm you opened
`/dev/ttyUSB0` (primary), not `/dev/ttyUSB1` (secondary), at `115200`.

**`pio device monitor` errors about a terminal / hangs.**
`pio device monitor` needs an interactive TTY. From a non-interactive shell
use the pyserial one-liner or `python3 -m serial.tools.miniterm` in
Section 3.

**Inquiry finds nothing.**
The target must be **discoverable/visible** in its Bluetooth settings, and
the inquiry window is only ~10s — press **PLAY/P** again to re-sweep. Modern
phones drop out of discoverable mode quickly, so toggle the target back into
the pairing screen.

**SDP returns `FAILED`.**
The target may have moved out of range, refused the page, or wasn't actually
discoverable. Re-run INQUIRY, re-select with UP/DOWN, and retry SDP.

---

## 8. Concept primer

**Inquiry + SDP = shared recon.** Both attacks below begin identically:
a BR/EDR **inquiry** to find nearby discoverable devices and their addresses,
then an **SDP** query against a chosen target to enumerate which services it
exposes. SDP is what tells you *whether* an attack is even possible — you look
for the service UUID that the attack rides on before doing anything else.

**Bluejacking** = sending an **unsolicited OBEX Object Push** (`0x1105
OBEX-ObjectPush`) to a target — typically a vCard or short message that pops
up on the victim's screen. It's a *push*: you send data **to** the device. It
is annoyance/social-engineering, not data theft; nothing is read off the
target.

**Bluesnarfing** = an **unauthorized pull** of data **from** the target —
classically over OBEX / **PBAP** (`0x112F PhonebookAccess-PSE`) to lift the
phonebook, messages, or other objects without consent. This is the data-theft
attack. It's a **legacy vulnerability**: it relied on old stacks that exposed
OBEX/PBAP without authentication, and it **usually fails on modern devices**,
which require pairing/authorization before serving PBAP. In this lab you'll
typically *see* the `0x112F` service in SDP but the actual pull is refused —
which is itself the lesson about how the vuln was closed.

Both start with the same `inquiry → SDP` recon because you cannot push or pull
over a service you haven't first discovered and confirmed the target offers.
