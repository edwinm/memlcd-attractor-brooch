// Generative brooch — animated Clifford attractor on a SHARP memory LCD.
//
//   x' = sin(a*y) + c*cos(a*x)
//   y' = sin(b*x) + d*cos(b*y)
//
// Every frame runs the same orbit from the same start point for the same
// number of iterations; only a, b, c and d move, and they move slowly. That is
// what makes the cloud morph instead of sparkle (HANDOFF.md §7).
//
// Each boot picks one of several verified attractors at random, and a random
// point on its drift path, so the brooch shows different artwork every time it
// is switched on. The orbit's start point is deliberately left fixed — see
// seedPhases().

#include <Arduino.h>
#include <math.h>

#include "fasttrig.h"
#include "sharp_lcd.h"

namespace {

constexpr int W = sharp::WIDTH;
constexpr int H = sharp::HEIGHT;

// §7 suggests starting at 40k, and that works, but it leaves compute at 88 ms
// against a 100 ms frame — no headroom. Cutting the count is the lever §6 names
// first, and a host sweep showed 28k costs nothing: worst-case coverage is
// identical (0.165) and frame-to-frame smoothness is marginally better.
constexpr int ITERS = 28000;
constexpr int SETTLE = 200;         // discard the approach to the attractor
constexpr uint32_t FRAME_MS = 100;  // 10 fps
constexpr float MIN_COVERAGE = 0.04f;

// Border kept clear around the image, in pixels of panel consumed (half on
// each side). The attractor does not reach its analytic bounds evenly, so the
// visible gap lands at roughly 8px top/bottom and 17px left/right.
constexpr int MARGIN = 16;

constexpr float INV_TAU = 0.15915494f;

uint8_t dens[W * H];
uint8_t tone[256];
uint8_t bayer[64];

// Temporal accumulator, holding roughly 2^ACC_SHIFT frames of density in an
// exponential moving average.
//
// §7 says an identical seed and iteration count every frame stops the cloud
// sparkling. It does make the render deterministic — with the parameters frozen
// the output is bit-identical, measured 0.00% pixel churn. But the map is
// chaotic, so once the parameters move even slightly the orbit decorrelates
// within a couple of hundred iterations and lands on an entirely different set
// of pixels. The attractor's *shape* barely changes; which pixels get hit
// changes wholesale. That reads as boiling even though the dither below is
// strictly ordered.
//
// Averaging the density over several frames lets the stable shape drive the
// dither instead of one particular sample of it. Measured over a 120-frame
// sweep, churn between frames k apart:
//
//              k=1     k=60          k=1 as % of k=60
//   before    4.54%    7.76%              59%
//   >>3       0.93%    6.08%              15%
//
// i.e. 4.9x less frame-to-frame flicker while keeping 78% of the long-range
// morph. >>4 flickers slightly less but costs more of the animation.
constexpr int ACC_SHIFT = 3;
uint16_t accum[W * H];
bool accum_primed = false;

// Ordered Bayer 8x8, never random (§7). Ordered dither is deterministic in
// screen space, so regions whose density didn't change stay pixel-identical
// from frame to frame. Random dithering boils.
const uint8_t BAYER_RAW[64] = {
     0, 32,  8, 40,  2, 34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26,
    12, 44,  4, 36, 14, 46,  6, 38, 60, 28, 52, 20, 62, 30, 54, 22,
     3, 35, 11, 43,  1, 33,  9, 41, 51, 19, 59, 27, 49, 17, 57, 25,
    15, 47,  7, 39, 13, 45,  5, 37, 63, 31, 55, 23, 61, 29, 53, 21,
};

// The curated parameter path (§7). The four rates are mutually incommensurate
// so the animation never repeats.
//
// Chosen by host search over candidate sets x amplitudes, scored on whether the
// ink level ever collapses — a frame whose orbit degenerates goes pale and
// reads as a stutter. Two things that search taught us:
//
//   - 600 frames is far too short to judge a path. The slowest drift here
//     cycles every ~1755 frames, and sets that looked immaculate over 600
//     (coverage never below 45%) collapsed to 0.3% once run to 4000.
//   - The previous set (-1.4, 1.6, 1.0, 0.7) has coverage minima of 0.0% at
//     every amplitude tried. It was never safe; short sweeps just missed it.
//
// Measured over 5000 frames, against the set this replaces:
//
//                     cov min   ink median   ink min   worst 1-frame drop
//   -1.4 1.6 1.0 0.7     0.0%        9.9%      0.1%          3.3%
//   this set            32.3%       13.2%     12.3%          0.7%
//
// Ink minimum sitting just under the median is the number that matters: panel
// brightness is now near-constant, so no frame reads as a flash.
// One of these is chosen at random each boot. Jittering the phases within a
// single set was not enough to read as different artwork: ±0.03 around one set
// reshuffles the filaments but keeps the same picture (~80% of inked pixels
// differ, where two unrelated clouds differ by ~178%). Different base sets land
// at 100-161%, which is a genuinely different image.
//
// Every entry is verified twice over. First, across its whole drift box at 1000
// random points, never dropping below 20% coverage — so no boot can come up
// degenerate. That sample count is not incidental: an 80-point screen passed 16
// candidates, of which 10 turned out to collapse (several below 1%) once tested
// properly. Second, each is run for 600 frames and checked for ink stability;
// a set at (1.300, -1.525, 1.289, -0.886) passed the box test but swung between
// 7.2% and 11.5% ink, which is the pale-frame flicker in another guise, so it
// was dropped. The six here hold within 0.9 points frame to frame.
constexpr float SETS[][4] = {
    {-1.600f,  1.900f, -0.900f, -1.700f},  // box min 35.4%
    {-1.215f,  1.945f,  1.012f,  1.706f},  // box min 23.0%
    {-1.581f, -1.346f,  1.945f, -1.710f},  // box min 40.8%
    { 1.940f, -1.616f,  1.302f, -1.095f},  // box min 41.4%
    { 1.739f, -1.469f, -1.798f, -1.263f},  // box min 40.5%
    { 1.165f, -1.545f, -1.851f,  1.956f},  // box min 42.2%
};
constexpr int N_SETS = (int)(sizeof(SETS) / sizeof(SETS[0]));

// The set picked for this boot.
float BASE[4];

// Drift velocity is AMP * RATE. The tight 0.03 amplitude keeps every set clear
// of its degenerate regions, so speed is bought with rate instead: these are 8x
// the original 0.00310/0.00223/0.00417/0.00179.
//
// Going faster costs nothing in smoothness here, which is not obvious. Measured
// across all six sets, frame-to-frame churn is flat at 2.06% from 4x to 16x
// while churn over 20 frames climbs 4.55% -> 6.39%: the flicker floor is set by
// the accumulator, not by how fast the parameters move. So the animation gets
// more motion per unit of flicker as it speeds up, and there is headroom to go
// faster still if you want it.
constexpr float AMP = 0.03f;
constexpr float RATE[4] = {0.02480f, 0.01784f, 0.03336f, 0.01432f};

constexpr float TAU = 6.28318531f;

uint32_t frame = 0;

// Drift phase per parameter, in radians, kept wrapped into [0, TAU).
//
// Accumulating the phase rather than evaluating sinf(frame * RATE) matters for
// more than seeding: frame only ever grows, so after a day at 10 fps the
// argument is ~10,700 radians, where a 24-bit mantissa leaves about 0.001 rad
// of resolution and the drift visibly coarsens. Wrapping keeps the precision
// constant no matter how long the brooch has been running.
float phase[4];

// Whether to lay the attractor down a quarter turn. Which way round fills the
// panel better depends on the attractor's aspect ratio versus the panel's, so
// it is derived from BASE in setup() rather than assumed — an earlier hardcoded
// quarter turn was correct for one parameter set and quietly wrong for the
// next, leaving the image jammed against the left and right edges with a 33px
// gap top and bottom. Decided once, never per frame, so it cannot flip
// mid-animation.
bool rotate_frame = false;

struct Stats {
  float coverage;
  uint32_t compute_ms;
  uint32_t transfer_ms;
  bool held;
};

// Draw 32 bits from the nRF52840's hardware RNG.
//
// We never start the SoftDevice, so the peripheral is ours to drive directly.
// The bounded spin means that if a future change does enable the SoftDevice —
// which takes ownership of the RNG — this degrades to a weak fallback instead
// of hanging forever at boot.
uint32_t hwRandom() {
  uint32_t v = 0;
  NRF_RNG->EVENTS_VALRDY = 0;
  NRF_RNG->TASKS_START = 1;
  for (int i = 0; i < 4; i++) {
    uint32_t spins = 0;
    while (!NRF_RNG->EVENTS_VALRDY) {
      if (++spins > 2000000) {  // ~a second; the RNG needs well under 1 ms
        NRF_RNG->TASKS_STOP = 1;
        return v ^ micros() ^ NRF_FICR->DEVICEID[0];
      }
    }
    NRF_RNG->EVENTS_VALRDY = 0;
    v = (v << 8) | (uint8_t)NRF_RNG->VALUE;
  }
  NRF_RNG->TASKS_STOP = 1;
  return v;
}

// Pick this boot's attractor and where on its drift path to start.
//
// Note this deliberately does not touch the orbit's starting point: the map is
// chaotic, so any start collapses onto the same attractor within the 200
// settle iterations and every boot would still look identical. Where the
// parameters sit is what actually changes the picture.
//
// Seeding the four phases independently reaches anywhere in the box
// BASE +/- AMP, which is wider than the 1-D path the drift traces. Sampled at
// 3000 random points in that box, coverage stays above 35%, so no seed can
// land on a degenerate parameter set. (That holds at AMP 0.03 and 0.05; by
// 0.08 the box contains collapses.)
void seedPhases() {
  const uint32_t pick = hwRandom() % (uint32_t)N_SETS;
  for (int i = 0; i < 4; i++) BASE[i] = SETS[pick][i];
  for (int i = 0; i < 4; i++) {
    phase[i] = (float)(hwRandom() >> 8) * (TAU / 16777216.0f);
  }
}

void advancePhases() {
  for (int i = 0; i < 4; i++) {
    phase[i] += RATE[i];
    if (phase[i] >= TAU) phase[i] -= TAU;
  }
}

// Run the orbit into the density buffer. Returns the fraction of the panel it
// touched — the caller uses this to spot a degenerate parameter set.
float plotOrbit() {
  float p[4];
  for (int i = 0; i < 4; i++) p[i] = BASE[i] + AMP * sinf(phase[i]);

  // Fold 1/(2*pi) into a and b so the inner loop works in turns directly.
  const float at = p[0] * INV_TAU;
  const float bt = p[1] * INV_TAU;
  const float c = p[2];
  const float d = p[3];

  // Framing from the map's analytic bounds, |x| <= 1+|c| and |y| <= 1+|d|,
  // rather than a per-frame min/max pass. Re-measuring every frame re-frames
  // every frame, which makes the whole cloud breathe; these bounds drift
  // smoothly as c and d do.
  const float bx = 1.0f + fabsf(c);
  const float by = 1.0f + fabsf(d);
  const bool rot = rotate_frame;
  const float wx = rot ? by : bx;  // half-range mapped across the panel
  const float wy = rot ? bx : by;  // half-range mapped down the panel
  const float s = fminf((W - MARGIN) / (2.0f * wx), (H - MARGIN) / (2.0f * wy));
  const float ox = (W - 2.0f * wx * s) * 0.5f;
  const float oy = (H - 2.0f * wy * s) * 0.5f;

  memset(dens, 0, sizeof(dens));

  // Identical seed and iteration count every frame (§7).
  float x = 0.1f, y = 0.1f;
  uint32_t touched = 0;

  for (int i = 0; i < ITERS; i++) {
    const float nx = sin_turns(at * y) + c * cos_turns(at * x);
    const float ny = sin_turns(bt * x) + d * cos_turns(bt * y);
    x = nx;
    y = ny;
    if (i < SETTLE) continue;

    // rot is loop-invariant, so this costs a perfectly predicted branch.
    const int px = (int)(((rot ? y : x) + wx) * s + ox);
    const int py = (int)(((rot ? x : y) + wy) * s + oy);
    if ((unsigned)px >= (unsigned)W || (unsigned)py >= (unsigned)H) continue;

    uint8_t *cell = &dens[py * W + px];
    if (*cell == 0) touched++;
    if (*cell < 255) (*cell)++;
  }

  return touched / (float)(W * H);
}

// Fold this frame into the accumulator, then set the exposure from what the
// accumulator actually holds.
//
// Deriving the gain from *this frame's* touched count instead was a real bug:
// the curve was computed from one frame but applied to an 8-frame average, so
// whenever the two disagreed the exposure was wrong for a frame and the panel
// flashed pale. On a coverage dip from 20% to 2% it drove ink from 6.6% to
// 0.7% — a near-whiteout. Measuring the accumulator instead holds the same
// frame at 7.2% -> 6.2%.
void accumulateAndExpose() {
  // On the very first frame seed the accumulator at its steady-state value, so
  // the image appears at once rather than fading up from blank over ~8 frames.
  if (!accum_primed) {
    for (int i = 0; i < W * H; i++) accum[i] = (uint16_t)dens[i] << ACC_SHIFT;
    accum_primed = true;
  }

  uint32_t touched = 0;
  for (int i = 0; i < W * H; i++) {
    // Steady state is dens << ACC_SHIFT, so the value read back below is on the
    // same scale as dens and the tone curve needs no rescaling.
    const uint16_t a = accum[i] - (accum[i] >> ACC_SHIFT) + dens[i];
    accum[i] = a;
    if (a >> ACC_SHIFT) touched++;
  }

  // Auto-exposure, then tone-map: aim for the average-density pixel to land
  // mid-grey. Building the curve as a 256-entry table keeps expf() out of the
  // per-pixel loop entirely — 256 calls a frame is noise.
  const float gain = 0.42f * touched / (float)ITERS;
  tone[0] = 0;
  for (int i = 1; i < 256; i++) {
    tone[i] = (uint8_t)(255.0f * (1.0f - expf(-i * gain)));
  }
}

void ditherToPanel() {
  for (int y = 0; y < H; y++) {
    uint8_t *row = sharp::line(y);
    memset(row, sharp::WHITE, sharp::BYTES_PER_LINE);
    const uint16_t *a = &accum[y * W];
    const uint8_t *thr = &bayer[(y & 7) * 8];
    for (int x = 0; x < W; x++) {
      const uint8_t v = (uint8_t)(a[x] >> ACC_SHIFT);
      if (v && tone[v] > thr[x & 7]) {
        row[x >> 3] &= ~(1u << (x & 7));  // ink = clear the bit (black)
      }
    }
  }
}

Stats renderFrame() {
  Stats st;
  const uint32_t t0 = millis();
  st.coverage = plotOrbit();

  // A degenerate parameter set: keep showing the previous image rather than a
  // near-empty one. The phase still advances — holding it would recompute the
  // same bad parameters forever and the animation would never restart.
  // With the curated path above, coverage stays above 23% and this never fires
  // — it is a backstop for future parameter changes, not part of normal
  // operation. Holding is why a bad frame used to read as a stutter.
  st.held = st.coverage < MIN_COVERAGE;
  if (!st.held) {
    accumulateAndExpose();
    ditherToPanel();
  }
  // Advance regardless: holding the phase on a bad frame would recompute the
  // same bad parameters forever and the animation would never restart.
  advancePhases();
  frame++;

  const uint32_t t1 = millis();
  sharp::refresh();  // unconditional: VCOM has to keep alternating (§4)
  const uint32_t t2 = millis();

  st.compute_ms = t1 - t0;
  st.transfer_ms = t2 - t1;
  return st;
}

}  // namespace

void setup() {
  Serial.begin(115200);

  fasttrig_init();
  for (int i = 0; i < 64; i++) {
    bayer[i] = (uint8_t)(((BAYER_RAW[i] + 0.5f) / 64.0f) * 0.92f * 255.0f);
  }

  seedPhases();

  // Pick the orientation that fills the panel best, from the base parameters.
  {
    const float bx0 = 1.0f + fabsf(BASE[2]);
    const float by0 = 1.0f + fabsf(BASE[3]);
    const float upright = fminf((W - MARGIN) / (2.0f * bx0),
                               (H - MARGIN) / (2.0f * by0));
    const float turned = fminf((W - MARGIN) / (2.0f * by0),
                               (H - MARGIN) / (2.0f * bx0));
    rotate_frame = turned > upright;
  }

  sharp::begin();
  sharp::refresh();  // white panel, so a dead SPI bus is obvious immediately
}

void loop() {
  const uint32_t start = millis();
  const Stats st = renderFrame();

  static uint32_t last_report = 0;
  if (start - last_report >= 1000) {
    last_report = start;
    // Integer-only formatting: newlib-nano's printf has no float support.
    Serial.print("frame ");
    Serial.print(frame);
    Serial.print("  compute ");
    Serial.print(st.compute_ms);
    Serial.print(" ms  spi ");
    Serial.print(st.transfer_ms);
    Serial.print(" ms  coverage ");
    Serial.print((int)(st.coverage * 1000.0f));
    Serial.print("/1000");
    Serial.println(st.held ? "  (held: degenerate)" : "");
  }

  const uint32_t elapsed = millis() - start;
  if (elapsed < FRAME_MS) delay(FRAME_MS - elapsed);
}
