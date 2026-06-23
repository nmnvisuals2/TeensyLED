/*
 * Teensy 4.1 — Serial LED driver for 150 WS2812B LEDs
 *
 * HOST → TEENSY  frame:
 *   [0xAA][0x55]  magic header (2 bytes)
 *   [R0..R149][G0..G149][B0..B149]  pixel data (450 bytes) — TD planar layout
 *   [XOR]         XOR of all 450 data bytes (1 byte)
 *   Total: 453 bytes
 *
 * TouchDesigner planar layout (same as ArtNet TOP→CHOP output):
 *   bytes   0–149  = R channel for LEDs 0–149
 *   bytes 150–299  = G channel for LEDs 0–149
 *   bytes 300–449  = B channel for LEDs 0–149
 *
 * TEENSY → HOST  response (1 byte):
 *   0x4F  ('O') frame accepted + LEDs updated
 *   0x45  ('E') checksum mismatch, frame dropped
 *
 * Use USB serial (default) — baud rate irrelevant for USB CDC.
 * For hardware UART on any GPIO, define USE_UART and set UART_BAUD.
 */

#include <Arduino.h>
#include <FastLED.h>

// ── Configuration ─────────────────────────────────────────────────────────────
#define NUM_LEDS        150
#define DATA_PIN        1          // LED data output — change to any GPIO
#define LED_TYPE        WS2812B
#define COLOR_ORDER     GRB
#define BRIGHTNESS      255

// Uncomment to use hardware UART (Serial1) instead of USB CDC
// #define USE_UART
// #define UART_BAUD    4000000   // 4 Mbaud — max reliable on most boards

#define RX_TIMEOUT_US   50000      // 50 ms max to receive a complete frame
// ─────────────────────────────────────────────────────────────────────────────

#ifdef USE_UART
  #define PORT  Serial1
#else
  #define PORT  Serial
#endif

#define HDR0         0xAA
#define HDR1         0x55
#define ACK_OK       0x4F
#define ACK_ERR      0x45
#define FRAME_BYTES  (NUM_LEDS * 3)   // 450

CRGB leds[NUM_LEDS];
static uint8_t rxBuf[FRAME_BYTES];

// Receive exactly `n` bytes into `dst` before `deadline` (micros).
static bool recvExact(uint8_t *dst, int n, uint32_t deadline) {
    int got = 0;
    while (got < n) {
        int avail = PORT.available();
        if (avail > 0) {
            int chunk = (avail < n - got) ? avail : n - got;
            got += PORT.readBytes(dst + got, chunk);
        }
        if ((int32_t)(micros() - deadline) >= 0) return false;
    }
    return true;
}

void setup() {
#ifdef USE_UART
    PORT.begin(UART_BAUD);
#else
    PORT.begin(0);   // USB CDC: baud rate field ignored
#endif
    PORT.setTimeout(5);  // 5 ms readBytes timeout (backup; tight loop is primary)

    FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS)
           .setCorrection(TypicalLEDStrip);
    FastLED.setMaxRefreshRate(0);  // no artificial rate cap
    FastLED.setBrightness(BRIGHTNESS);
    for (int flash = 0; flash < 2; flash++) {
        fill_solid(leds, NUM_LEDS, CRGB::Red);
        FastLED.show();
        delay(300);
        FastLED.clear(true);
        delay(200);
    }
}

void loop() {
    if (!PORT.available()) return;

    uint8_t b = PORT.read();
    if (b != HDR0) return;

    uint32_t deadline = micros() + RX_TIMEOUT_US;

    // second magic byte
    while (!PORT.available()) {
        if ((int32_t)(micros() - deadline) >= 0) return;
    }
    if (PORT.read() != HDR1) return;

    // 450 bytes of pixel data
    if (!recvExact(rxBuf, FRAME_BYTES, deadline)) return;

    // 1 byte checksum
    while (!PORT.available()) {
        if ((int32_t)(micros() - deadline) >= 0) return;
    }
    uint8_t chkRecv = PORT.read();

    uint8_t chkCalc = 0;
    for (int i = 0; i < FRAME_BYTES; i++) chkCalc ^= rxBuf[i];

    if (chkCalc != chkRecv) {
        PORT.write(ACK_ERR);
        return;
    }

    // Planar layout: R0..R149 | G0..G149 | B0..B149
    for (int i = 0; i < NUM_LEDS; i++) {
        leds[i].r = rxBuf[i];
        leds[i].g = rxBuf[i + NUM_LEDS];
        leds[i].b = rxBuf[i + NUM_LEDS * 2];
    }
    FastLED.show();
    PORT.write(ACK_OK);
}
