// Driver for the SHARP LS013B7DH05 memory LCD on the Adafruit 3502 v1.1 breakout.
//
// Three things about this panel are the opposite of what you'd assume, and each
// one produces a blank or garbled screen on its own (HANDOFF.md §4):
//   - CS is ACTIVE HIGH. Idle it low, raise it for the whole transfer.
//   - The bus is LSB-first, CPOL = CPHA = 0.
//   - Clock must stay at or below 2 MHz.
//
// VCOM must keep alternating even when the image never changes, or DC bias
// builds up and physically damages the panel. refresh() toggles it, so refresh()
// has to be called at >= 1 Hz no matter what — including on frames where nothing
// was redrawn.

#pragma once

#include <Arduino.h>

namespace sharp {

// HANDOFF.md §2 lists this panel as 168x144, but that is the wrong way round
// for how it is actually addressed: it takes 144 pixels per line over 168
// lines. Confirmed empirically with probe/ — at 168x144 every line was 21 bytes
// instead of 18, which sheared the whole stream into noise. Same pixel count,
// portrait rather than landscape.
constexpr int WIDTH = 144;
constexpr int HEIGHT = 168;
constexpr int BYTES_PER_LINE = WIDTH / 8;  // 18

// Pixel polarity: a set bit is white, a clear bit is black.
constexpr uint8_t WHITE = 0xFF;
constexpr uint8_t BLACK = 0x00;

void begin();

// The 21 pixel bytes for one line, addressed in place inside the transmit
// buffer. Bit (x & 7) of byte (x >> 3) is pixel x — LSB-first shifts bit 0 out
// first, so bit 0 is the leftmost pixel.
uint8_t *line(int y);

void fill(uint8_t value);

// Push the whole framebuffer and toggle VCOM.
void refresh();

}  // namespace sharp
