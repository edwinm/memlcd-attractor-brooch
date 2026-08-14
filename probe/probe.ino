// Geometry prober for the SHARP breakout.
//
// The main firmware assumes the panel is 168x144 (LS013B7DH05, Adafruit 3502),
// which is what HANDOFF.md §2 specifies. The board in hand has a DI/CLK
// silkscreen rather than the MOSI/SCLK of the v1.1 breakout §3 describes, so
// that assumption is unverified — and a wrong line width desynchronises the
// whole stream, which is exactly what a garbled-but-animating panel looks like.
//
// This cycles through candidate geometries, ~4 s each, drawing:
//   - a 3px black border hugging the assumed panel edge
//   - a corner-to-corner diagonal
//   - N filled squares across the middle, where N is the candidate number
//
// The correct geometry is the one where the border is a clean unbroken
// rectangle framing the whole screen. Count its squares and report the number.

#include <Arduino.h>
#include <SPI.h>

static const int PIN_CS = D7;
static const int PIN_DISP = D9;

static const uint8_t CMD_WRITE = 0x01;  // LSB-first twins of the usual 0x80/0x40
static const uint8_t CMD_VCOM = 0x02;

struct Geometry {
  int w, h;
  const char *name;
};

static const Geometry CANDIDATES[] = {
    {168, 144, "168x144  LS013B7DH05 (Adafruit 3502) - what HANDOFF assumes"},
    {96, 96, "96x96    LS013B4DN04 (Adafruit 1393)"},
    {128, 128, "128x128  LS013B7DH03"},
    {144, 168, "144x168  168x144 rotated (portrait)"},
    {400, 240, "400x240  LS027B7DH01 (Adafruit 4694)"},
};
static const int N_CANDIDATES = sizeof(CANDIDATES) / sizeof(CANDIDATES[0]);

// Sized for the largest candidate: 1 + 240*(1+50+1) + 1
static uint8_t tx[1 + 240 * 52 + 1];
static uint8_t vcom = CMD_VCOM;
static int curW, curH, curBPL;
static size_t curLen;

static uint8_t *lineAt(int y) { return &tx[1 + y * (curBPL + 2) + 1]; }

static void setPixel(int x, int y) {
  if ((unsigned)x >= (unsigned)curW || (unsigned)y >= (unsigned)curH) return;
  lineAt(y)[x >> 3] &= ~(1u << (x & 7));  // black = clear the bit
}

static void buildGeometry(int w, int h) {
  curW = w;
  curH = h;
  curBPL = w / 8;
  const int stride = curBPL + 2;
  curLen = 1 + (size_t)h * stride + 1;

  memset(tx, 0, curLen);
  for (int y = 0; y < h; y++) {
    tx[1 + y * stride] = (uint8_t)(y + 1);      // line addresses are 1-indexed
    memset(lineAt(y), 0xFF, curBPL);            // white
  }
}

static void drawPattern(int n) {
  // 3px border hugging the panel edge
  for (int x = 0; x < curW; x++)
    for (int t = 0; t < 3; t++) { setPixel(x, t); setPixel(x, curH - 1 - t); }
  for (int y = 0; y < curH; y++)
    for (int t = 0; t < 3; t++) { setPixel(t, y); setPixel(curW - 1 - t, y); }

  // corner-to-corner diagonal
  for (int x = 0; x < curW; x++) {
    const int y = (int)((int64_t)x * (curH - 1) / (curW - 1));
    setPixel(x, y);
    setPixel(x, y + 1);
  }

  // n filled squares across the middle — this is the number to report
  const int side = 14;
  const int gap = 10;
  const int total = n * side + (n - 1) * gap;
  const int x0 = (curW - total) / 2;
  const int y0 = (curH - side) / 2;
  for (int i = 0; i < n; i++)
    for (int dy = 0; dy < side; dy++)
      for (int dx = 0; dx < side; dx++)
        setPixel(x0 + i * (side + gap) + dx, y0 + dy);
}

static void refresh() {
  tx[0] = CMD_WRITE | vcom;
  vcom ^= CMD_VCOM;
  SPI.beginTransaction(SPISettings(2000000, LSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, HIGH);  // active high
  SPI.transfer(tx, nullptr, curLen);
  digitalWrite(PIN_CS, LOW);
  SPI.endTransaction();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, LOW);
  SPI.begin();
  pinMode(PIN_DISP, OUTPUT);  // after SPI.begin(), which claims D9 as MISO
  digitalWrite(PIN_DISP, HIGH);
}

void loop() {
  for (int i = 0; i < N_CANDIDATES; i++) {
    buildGeometry(CANDIDATES[i].w, CANDIDATES[i].h);
    drawPattern(i + 1);
    Serial.print("[");
    Serial.print(i + 1);
    Serial.print(" square(s)]  ");
    Serial.println(CANDIDATES[i].name);
    // Hold ~4 s, refreshing so VCOM keeps alternating (§4).
    for (int k = 0; k < 16; k++) { refresh(); delay(250); }
  }
  Serial.println("--- repeating ---");
}
