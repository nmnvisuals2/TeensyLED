# TeensyLED | Teensy Board Program for TouchDesigner

**Low-latency WS2812B LED driver for Teensy 4.1, controlled over USB serial from TouchDesigner.**

Replaces ArtNet/UDP with a direct USB CDC serial connection for the lowest possible end-to-end latency. TouchDesigner sends a compact binary frame; the Teensy replies with a single ACK byte, enabling perfect frame-locked flow control.

<!-- Platform & Language -->
![C++](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Arduino](https://img.shields.io/badge/Arduino-Framework-00979D?style=flat-square&logo=arduino&logoColor=white)
![Python](https://img.shields.io/badge/Python-3.x-3776AB?style=flat-square&logo=python&logoColor=white)

<!-- Tools & Libraries -->
![PlatformIO](https://img.shields.io/badge/PlatformIO-IDE-FF7F00?style=flat-square&logo=platformio&logoColor=white)
![FastLED](https://img.shields.io/badge/FastLED-3.9.0-FF0000?style=flat-square)
![TouchDesigner](https://img.shields.io/badge/TouchDesigner-2023%2B-00A4E4?style=flat-square)

<!-- Hardware -->
![Teensy](https://img.shields.io/badge/Teensy-4.1-0073CF?style=flat-square)
![WS2812B](https://img.shields.io/badge/WS2812B-150%20LEDs-brightgreen?style=flat-square)
![USB CDC](https://img.shields.io/badge/USB-CDC%20Serial-grey?style=flat-square&logo=usb&logoColor=white)

<!-- Metrics -->
![Latency](https://img.shields.io/badge/Latency-~5ms%20round%20trip-blueviolet?style=flat-square)
![Frame size](https://img.shields.io/badge/Frame-453%20bytes-informational?style=flat-square)
![Max FPS](https://img.shields.io/badge/Max%20FPS-~166-success?style=flat-square)
![Protocol](https://img.shields.io/badge/Protocol-Binary%20%2B%20XOR-yellow?style=flat-square)

---

## Hardware
<!-- @import "[TOC]" {cmd="toc" depthFrom=1 depthTo=6 orderedList=false} -->


| Part | Detail |
|---|---|
| Microcontroller | Teensy 4.1 |
| LEDs | 150× WS2812B |
| LED data pin | GPIO 1 (configurable) |
| Connection to host | USB (native USB CDC — no driver needed) |

**Wiring**

```
Teensy 4.1 GPIO 1  ──────►  WS2812B Data In
Teensy 4.1 GND     ──────►  WS2812B GND
External 5V PSU    ──────►  WS2812B 5V
```

> Connect a 300–500 Ω resistor in series on the data line and a 100 µF capacitor across the LED strip power rails to suppress noise.

---

## Firmware

### Requirements

- [PlatformIO](https://platformio.org/) (VS Code extension or CLI)
- Teensy 4.1 board support installed via PlatformIO

### Build & Flash

```bash
# Clone / open in VS Code with PlatformIO extension
# then:
pio run --target upload
```

PlatformIO will automatically fetch the only dependency:

```
fastled/FastLED @ ^3.9.0
```

### Configuration

All options are at the top of [src/main.cpp](src/main.cpp):

```cpp
#define NUM_LEDS     150    // number of LEDs in the strip
#define DATA_PIN     1      // WS2812B data output pin — any free GPIO
#define BRIGHTNESS   255    // global brightness (0–255)
```

**Hardware UART instead of USB CDC** — useful if you need to drive the Teensy from a non-PC host on a specific GPIO pin:

```cpp
// Uncomment both lines in main.cpp:
#define USE_UART
#define UART_BAUD    4000000    // 4 Mbaud
```

Serial1 is used (pins 0 RX / 1 TX by default on Teensy 4.1). Move `DATA_PIN` to a different GPIO when using UART since pin 1 becomes TX.

### Boot Behaviour

On power-up the strip flashes **red twice** to confirm the firmware is running and the LEDs are wired correctly, then clears and waits for serial frames.

---

## Serial Protocol

Every frame is **453 bytes**, no newlines, pure binary.

### Host → Teensy

```
┌────────┬────────┬─────────────────────────────────┬──────────┐
│ 0xAA   │ 0x55   │ 450 bytes pixel data             │ 1 byte   │
│ magic  │ magic  │ (planar RGB, see below)           │ XOR chk  │
└────────┴────────┴─────────────────────────────────┴──────────┘
  byte 0   byte 1   bytes 2–451                        byte 452
```

**Planar RGB layout** (matches TouchDesigner's ArtNet / Shuffle CHOP output directly):

```
bytes   0 – 149   →   R value for LED 0 … LED 149
bytes 150 – 299   →   G value for LED 0 … LED 149
bytes 300 – 449   →   B value for LED 0 … LED 149
```

**Checksum** — XOR 
<!-- @import "[TOC]" {cmd="toc" depthFrom=1 depthTo=6 orderedList=false} -->
of all 450 pixel bytes:

```python
chk = 0
for byte in data: chk ^= byte
```

### Teensy → Host (1 byte ACK)

| Byte | Meaning |
|---|---|
| `0x4F` (`'O'`) | Frame accepted, LEDs updated |
| `0x45` (`'E'`) | Checksum mismatch, frame dropped |

Wait for the ACK before sending the next frame. This doubles as flow control — the ACK arrives only after `FastLED.show()` completes (~4.5 ms for 150 LEDs), so you naturally cap at ~166 fps without any additional rate limiting.

---

## Latency Budget

| Stage | Time |
|---|---|
| USB CDC transfer (453 bytes) | < 1 ms |
| WS2812B output (150 LEDs @ 800 kHz) | ~4.5 ms |
| **Total frame round-trip** | **~5–6 ms** |

---

## TouchDesigner Setup

### Find the Teensy's serial port

Run once in the TD Textport (`Alt+T`):

```python
import serial.tools.list_ports
for p in serial.tools.list_ports.comports():
    print(p.device, p.description)
```

Look for `usbmodem` (macOS) or `COM*` (Windows) with "Teensy" in the description.

If `import serial` fails, install pyserial into TD's Python first:

```python
import subprocess, sys
subprocess.run([sys.executable, '-m', 'pip', 'install', 'pyserial'])
```

Restart TD after installing.

### Node graph

```
[Render / Movie TOP] → [TOP to CHOP] → [Shuffle CHOP] → [Execute DAT]
                                              │
                                         shuffle1
                                    450 ch × 1 sample
                                       values 0–255
```

The **Shuffle CHOP** (`shuffle1`) must output **450 channels, 1 sample each, values 0–255** in planar order — this is the default when using TD's ArtNet output pipeline.

### Option A — Serial DAT (no pyserial install needed)

1. Add a **Serial DAT**, name it `serial1`
2. Set **Port** to your Teensy port, **Active** → On
3. Baud rate value doesn't matter for USB CDC — use `115200`
4. Add an **Execute DAT**, enable **Frame End** only, paste:

```python
def onFrameEnd(frame):
    ser  = op('serial1')
    chop = op('shuffle1')
    NUM  = 150

    data = bytes(min(255, int(chop[i][0])) for i in range(NUM * 3))

    chk = 0
    for byte in data: chk ^= byte

    ser.sendBytes(b'\xAA\x55' + data + bytes([chk]))
```

### Option B — pyserial in Execute DAT

```python
import serial

_ser = None
PORT = '/dev/cu.usbmodem12345'   # ← your Teensy port
NUM  = 150

def _open():
    global _ser
    try:
        _ser = serial.Serial(PORT, timeout=0.05)
        print('[TeensyLED] Connected on', PORT)
    except Exception as e:
        print('[TeensyLED] Open failed:', e)
        _ser = None

def onStart():
    _open()

def onExit():
    global _ser
    if _ser and _ser.is_open:
        _ser.close()

def onFrameEnd(frame):
    global _ser
    if _ser is None or not _ser.is_open:
        _open()
        return

    chop = op('shuffle1')

    # 450 channels, 1 sample each, values already 0–255
    data = bytes(min(255, int(chop[i][0])) for i in range(NUM * 3))

    chk = 0
    for byte in data: chk ^= byte

    try:
        _ser.write(b'\xAA\x55' + data + bytes([chk]))
        ack = _ser.read(1)
        if ack == b'\x45':
            print('[TeensyLED] Checksum error')
    except Exception as e:
        print('[TeensyLED] Send failed:', e)
        _ser = None
```

---

## Troubleshooting

| Symptom | Fix |
|---|---|
| LEDs don't flash red on boot | Check wiring — data pin, GND, and 5V power |
| `ModuleNotFoundError: No module named 'serial'` | Run the pyserial pip install line in Textport then restart TD |
| Constant checksum errors in Textport | Usually a USB cable issue — try a different cable or port |
| LEDs show but colours are wrong | Change `COLOR_ORDER` in `main.cpp` (try `RGB` or `BGR`) |
| Port not found on macOS | `ls /dev/cu.usbmodem*` in Terminal; replug if nothing appears |
| Port not found on Windows | Device Manager → Ports (COM & LPT) → install [Teensy drivers](https://www.pjrc.com/teensy/td_download.html) if missing |

---

## File Structure

```
TeensyLED/
├── src/
│   └── main.cpp          firmware — serial receiver + LED driver
├── platformio.ini         board config + FastLED dependency
└── README.md
```
