#include "sharp_lcd.h"

#include <SPI.h>

namespace sharp {
namespace {

// Pin assignments from HANDOFF.md §3 — all on the XIAO's left pad row.
constexpr int PIN_CS = D7;
constexpr int PIN_SCLK = D8;
constexpr int PIN_DISP = D9;
constexpr int PIN_MOSI = D10;

// Command bits, expressed for LSB-first transmission: bit 0 goes out first, so
// these are the bit-reversed twins of the 0x80 / 0x40 you see in MSB-first code.
constexpr uint8_t CMD_WRITE = 0x01;
constexpr uint8_t CMD_VCOM = 0x02;

// One line on the wire is {address, 21 pixel bytes, trailer}.
constexpr int LINE_STRIDE = 1 + BYTES_PER_LINE + 1;  // 23

// The framebuffer lives interleaved inside the transmit buffer, so a refresh is
// one DMA transfer with no copying: command byte, 144 lines, closing trailer.
constexpr size_t TX_LEN = 1 + HEIGHT * LINE_STRIDE + 1;  // 3314
uint8_t tx[TX_LEN];

uint8_t vcom = CMD_VCOM;

}  // namespace

uint8_t *line(int y) { return &tx[1 + y * LINE_STRIDE + 1]; }

void fill(uint8_t value) {
  for (int y = 0; y < HEIGHT; y++) memset(line(y), value, BYTES_PER_LINE);
}

void begin() {
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, LOW);  // active high — idle is low

  // The variant's default SPI pins are already MISO=D9, SCK=D8, MOSI=D10,
  // which is exactly the wiring in §3 — nothing to remap.
  SPI.begin();

  // SPI.begin() claims D9 as MISO and configures it as an input, which fights
  // any digitalWrite (§5). Reclaim it afterwards; the panel is write-only, so
  // there is nothing to lose. DISP high = panel enabled.
  pinMode(PIN_DISP, OUTPUT);
  digitalWrite(PIN_DISP, HIGH);

  memset(tx, 0, TX_LEN);
  for (int y = 0; y < HEIGHT; y++) {
    tx[1 + y * LINE_STRIDE] = (uint8_t)(y + 1);  // line addresses are 1-indexed
  }
  fill(WHITE);
}

void refresh() {
  tx[0] = CMD_WRITE | vcom;
  vcom ^= CMD_VCOM;

  SPI.beginTransaction(SPISettings(2000000, LSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, HIGH);
  SPI.transfer(tx, nullptr, TX_LEN);
  digitalWrite(PIN_CS, LOW);
  SPI.endTransaction();
}

}  // namespace sharp
