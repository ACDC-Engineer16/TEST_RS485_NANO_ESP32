# RS485 Serial Bridge — ESP32 & Arduino Nano
### Full-Duplex PC ↔ RS485 ↔ MG51 Passthrough

## Table of Contents

1. [Project Overview](#1-project-overview)
2. [Variant 1 — ESP32 (Hardware UART)](#2-variant-1--esp32-hardware-uart)
3. [Variant 2 — Arduino Nano (SoftwareSerial + DE/RE)](#3-variant-2--arduino-nano-softwareserial--dere)
4. [Key Difference: Hardware UART vs Half-Duplex RS485 Transceiver](#4-key-difference-hardware-uart-vs-half-duplex-rs485-transceiver)
5. [Line Protocol](#5-line-protocol)
6. [Build & Upload](#6-build--upload)
7. [Troubleshooting](#7-troubleshooting)

---

## 1. Project Overview

Both sketches implement the same job: a **bidirectional bridge** between a PC (USB Serial Monitor) and an **RS485 bus connected to an MG51 microcontroller**. Anything typed in the Serial Monitor is sent out over RS485, and anything received over RS485 is printed back to the Serial Monitor.

```
PC (Serial Monitor) ←──USB──→ [ESP32 / Arduino Nano] ←──RS485──→ MG51
       115200 baud                                      9600 baud
```

| Variant | Board | RS485 Interface |
|---------|-------|-----------------|
| 1 | ESP32 (WROOM) | Hardware UART1, true full-duplex |
| 2 | Arduino Nano | SoftwareSerial + manual DE/RE direction control (half-duplex) |

---

## 2. Variant 1 — ESP32 (Hardware UART)

### Hardware

| Pin | Function |
|-----|----------|
| GPIO 16 | RS485_RX (UART1 RX) |
| GPIO 17 | RS485_TX (UART1 TX) |
| USB | Serial Monitor (UART0), 115200 baud |

```
PC ──USB──→ ESP32 UART0 (Serial)
                  │
            ESP32 UART1 (RS485Serial) ──→ RS485 transceiver ──→ MG51
            GPIO17(TX) / GPIO16(RX)         9600 baud, 8N1
```

> ESP32's UART1 is a genuine hardware peripheral — **TX and RX work simultaneously**, no direction switching needed at the MCU level (assuming the RS485 transceiver IC's DE/RE is either auto-direction or tied appropriately in hardware).

### How It Works

```c
HardwareSerial RS485Serial(1);             // Use ESP32 hardware UART1
RS485Serial.begin(9600, SERIAL_8N1, RS485_RX, RS485_TX);
```

**Setup:**
1. `Serial.begin(115200)` — USB debug/monitor link.
2. `RS485Serial.begin(9600, ...)` — RS485 link to MG51 at 9600 baud, remapped to GPIO16/17.
3. Flush any garbage bytes sitting in the RS485 RX buffer at boot.
4. Print ready banner.

**Loop — two independent relay paths:**

```
Path A: Serial (PC) → RS485Serial (MG51)
  - Read chars from USB until '\n'
  - Strip '\r', trim whitespace
  - If non-empty: send line + '\n' over RS485Serial
  - Echo confirmation: "[SENT TO MG51] <line>"

Path B: RS485Serial (MG51) → Serial (PC)
  - Read chars from RS485 until '\n'
  - Strip '\r', trim whitespace
  - If non-empty: print "[FROM MG51] <line>"
```

Both paths run every loop iteration via `while(Serial.available())` / `while(RS485Serial.available())` — fully concurrent, no blocking between directions.

---

## 3. Variant 2 — Arduino Nano (SoftwareSerial + DE/RE)

### Hardware

| Pin | Function |
|-----|----------|
| D10 | RS485_RX (RO on transceiver) |
| D8 | RS485_TX (DI on transceiver) |
| D9 | RS485_DE_RE — drives **both** DE and RE tied together |
| USB | Serial Monitor, 115200 baud |

```
PC ──USB──→ Arduino Nano Serial (hardware UART0)
                  │
            SoftwareSerial(D10, D8) ──→ RS485 Transceiver (MAX485 etc.) ──→ MG51
                  │                          ▲
            D9 ───┴─── DE/RE control ────────┘
                  (HIGH = transmit, LOW = receive)
```

> Arduino Nano has only **one hardware UART**, already used for USB Serial. RS485 communication uses **SoftwareSerial** (bit-banged) on D10/D8, and a typical **MAX485-style transceiver** requires explicit direction control via DE (Driver Enable) and RE (Receiver Enable), here wired together on D9.

### How It Works

```c
SoftwareSerial RS485Serial(RS485_RX, RS485_TX);
pinMode(RS485_DE_RE, OUTPUT);
digitalWrite(RS485_DE_RE, LOW);   // default: receive mode
```

**Setup:**
1. `Serial.begin(115200)` — USB debug link.
2. `RS485Serial.begin(9600)` — software-emulated UART for RS485.
3. DE/RE pin set **LOW** by default → transceiver starts in **listen mode**.
4. Flush stale RX bytes, print ready banner.

**Loop — Serial → RS485 (with direction switching):**

```c
while (Serial.available())
{
    char c = Serial.read();
    if (c == '\n')
    {
        u0_buf.trim();
        if (u0_buf.length() > 0)
        {
            digitalWrite(RS485_DE_RE, HIGH);   // ① switch to TRANSMIT
            RS485Serial.print(u0_buf);
            RS485Serial.print('\n');
            RS485Serial.flush();               // ② wait for TX buffer to empty
            delay(2);                          // ③ let the last bit finish on the wire
            digitalWrite(RS485_DE_RE, LOW);    // ④ switch back to RECEIVE
            Serial.println("[SENT TO MG51] " + u0_buf);
            u0_buf = "";
        }
    }
    else if (c != '\r') u0_buf += c;
}
```

**Loop — RS485 → Serial (read only, no direction switch needed):**

```c
while (RS485Serial.available())
{
    char c = RS485Serial.read();
    if (c == '\n') { ... print "[FROM MG51] ..." ... }
    else if (c != '\r') u1_buf += c;
}
```

### Direction-Switching Timeline (Variant 2 only)

```
DE/RE:  LOW (RX)                    HIGH (TX)                         LOW (RX)
        ───────────┐                ┌──────────────────────┐          ┌────────────
                    │                │  send buf + '\n'      │          │
                    └────────────────┘   flush()  delay(2ms) └──────────┘
                     ↑                                         ↑
              line ready to send                    bus released, back to listening
```

> The `delay(2)` after `flush()` is critical — RS485 transceivers need a brief moment after the last UART bit shifts out before DE can safely drop, or the final byte gets clipped on the bus.

---

## 4. Key Difference: Hardware UART vs Half-Duplex RS485 Transceiver

| Aspect | ESP32 (Variant 1) | Arduino Nano (Variant 2) |
|--------|-------------------|--------------------------|
| RS485 UART | Hardware UART1 | SoftwareSerial (bit-banged) |
| Direction control | None required in code | Manual DE/RE toggle around every TX |
| True full-duplex? | Yes, at the MCU/UART level | No — RS485 itself is inherently half-duplex; this code only avoids bus collisions via DE/RE timing |
| Timing risk | Low | `delay(2)` is timing-sensitive; too short = clipped last byte, too long = wasted bandwidth |
| Concurrent TX/RX | Both directions can be "in flight" simultaneously in code | TX and RX cannot physically happen at the same instant on the bus |

> Despite being called "full-duplex" in your description, true RS485 is a **half-duplex, multi-drop differential bus** at the electrical level. Both sketches *behave* full-duplex from the application's perspective (either side can initiate at any time), but only one device can physically drive the bus at once — Variant 2's DE/RE switching makes this explicit; Variant 1 likely relies on a transceiver IC with automatic flow control or a wired-OR / point-to-point setup where collision isn't a concern.

---

## 5. Line Protocol

Both variants use the same simple newline-delimited text protocol:

```
Sender:   "<text>" + '\n'
Receiver: strips '\r' as it arrives, buffers chars, on '\n' → trim() → process
```

| Element | Behavior |
|---------|----------|
| `\r` | Discarded character-by-character as it's received |
| `\n` | Line terminator — triggers processing |
| `.trim()` | Removes leading/trailing whitespace from the assembled line before use |
| Empty line | Silently ignored (length check before send/print) |

**Example console output (ESP32 or Nano, identical format):**

```
=== ESP32 READY ===
[SENT TO MG51] $010:1:050$
[FROM MG51] OK
[FROM MG51] !(65.02&28.05)
```

---

## 6. Build & Upload

### Variant 1 — ESP32

1. Open in **Arduino IDE** with ESP32 board package installed.
2. Select your ESP32 board (e.g., "ESP32 Dev Module").
3. Wire RS485 transceiver: GPIO17→DI, GPIO16←RO, transceiver A/B to MG51's RS485 bus.
4. Upload, open Serial Monitor at **115200 baud**, line ending **Newline**.

### Variant 2 — Arduino Nano

1. Open in **Arduino IDE**.
2. Install/confirm **SoftwareSerial** library (bundled with Arduino IDE by default).
3. Select **Arduino Nano** board, correct processor (Old/New Bootloader as needed).
4. Wire: D8→DI, D10←RO, D9→DE+RE (tied together) on transceiver, A/B to MG51's RS485 bus.
5. Upload, open Serial Monitor at **115200 baud**, line ending **Newline**.

---

## 7. Troubleshooting

| Symptom | Likely Cause | Fix |
|---------|-------------|-----|
| `=== READY ===` never appears | Wrong board/COM port selected | Re-check Tools → Board/Port |
| Nothing received from MG51 (either variant) | RS485 A/B wires swapped, or baud mismatch | Verify MG51 is also at 9600 baud; try swapping A/B |
| Nano: last character of sent line missing | `delay(2)` too short for the wire | Increase to `delay(3)`–`delay(5)` |
| Nano: nothing sent at all | DE/RE pin not toggling, or wired to wrong transceiver pins | Confirm D9 reaches both DE and RE pins on transceiver |
| ESP32: garbled text on RS485Serial | GPIO16/17 conflict with another peripheral, or wrong UART pins for your board variant | Confirm GPIO16/17 are free and correctly wired to transceiver |
| Both: messages get mixed/concatenated | Sender not terminating with `\n`, or transmission too fast for receiver to keep up | Confirm every send ends with `'\n'`; check MG51 buffer size |
| Nano: occasional bus collision / garbage | Both ends transmitting simultaneously | Add a turnaround delay or implement simple request/response handshaking at the protocol level |