# memlcd-attractor-brooch

A wearable brooch that draws a slowly morphing Clifford attractor on a SHARP
memory LCD, driven by a Seeed XIAO nRF52840. Everything is computed on-device
from parameters — no stored bitmaps, no host, no radio.

Each boot picks one of six verified attractors and a random point on its drift
path, so it shows different artwork every time it is switched on.

![A Clifford attractor rendered as black ordered dither on the silver SHARP
memory LCD, mounted on its blue Adafruit breakout](pics/lcd-closeup.jpeg)

*Running on the panel. The cloud morphs continuously; individual pixels hold
still.*

---

## Hardware

![The prototype on a breadboard: a XIAO nRF52840 with USB-C at left, a 100 mAh
LiPo cell below it, and a ribbon cable running to the display breakout, which is
showing a different attractor](pics/breadboard-prototype.jpeg)

*Bench prototype — a different attractor from the photo above, because the board
picks one at random each boot. Enclosure and pin back still to do.*

| Ref | Part | Notes |
|---|---|---|
| U1 | Seeed XIAO nRF52840 | Cortex-M4F @ 64 MHz, 256 KB RAM, onboard LiPo charger |
| U2 | Adafruit SHARP memory LCD breakout | **144 × 168**, 1.3", 1-bit |
| BT1 | LiPo 100 mAh, 401230 | 4 × 12 × 30 mm |
| SW1 | SPDT slide switch | in series with BAT+ |
| C1, C2 | 10 µF + 100 nF | across VIN/GND at the display end |

### Wiring

All display signals land on the XIAO's left pad row, so only one row needs
soldering.

| XIAO | Display | Silkscreen note |
|---|---|---|
| GND | GND | |
| 3V3 | VIN | the XIAO's `3V3` is a regulator **output** — don't drive it |
| D10 | MOSI | older breakout revisions label this `DI` |
| D9 | DISP | optional; pulled high on the board |
| D8 | SCLK | older revisions label this `CLK` |
| D7 | CS | |

Battery to the BAT+/BAT− pads on the underside, with SW1 breaking the + leg.
SW1 cuts BAT+ only, so USB charging and flashing still work with the brooch
switched off.

### Three things about this panel that will cost you an evening

- **CS is active HIGH.** Idle it low, raise it for the whole transfer. Getting
  this wrong produces no output at all.
- **The bus is LSB-first**, CPOL = CPHA = 0, clock ≤ 2 MHz. Wrong bit order
  gives mirrored, garbled bytes.
- **VCOM must keep alternating** even when the image never changes, or DC bias
  builds up and physically damages the panel. `refresh()` toggles it, so it must
  be called at ≥ 1 Hz regardless of whether anything was redrawn.

---

## Building and flashing

Uses the `arduino-cli` bundled inside Arduino IDE 2.x with Seeed's own nRF52
board package (`Seeeduino:nrf52:xiaonRF52840Sense`). PlatformIO's official
`nordicnrf52` platform has no XIAO board definition.

```bash
./build-uf2.sh
```

Then double-tap RESET on the XIAO — the LED pulses red and a `XIAO-SENSE`
volume mounts — and drag `build/firmware.uf2` onto it.

> [!WARNING]
> **Do not use serial DFU on macOS 26.5.1.** `./flash.sh` works on other hosts,
> but on this version each upload drives two abrupt USB CDC detach/attach cycles
> and reliably panics `com.apple.driver.usb.cdc` — a kernel NULL dereference
> that reboots the machine. The UF2 path programs over USB Mass Storage and
> never touches that driver. Reading the serial monitor is lower risk than
> flashing, but not zero.

`./build-uf2.sh probe` builds a panel-geometry prober instead: it cycles
candidate resolutions, drawing a border and a numbered pattern for each, so the
one that renders cleanly identifies the panel. Useful if you swap displays.

---

## How it works

Per frame, at 10 fps:

1. **Drift** — four attractor parameters move along mutually incommensurate
   sinusoids, so the animation never repeats.
2. **Orbit** — 28k iterations of the Clifford map into a `uint8` density buffer,
   from a fixed start point, discarding the first 200.
3. **Accumulate** — the density buffer folds into an 8-frame exponential moving
   average.
4. **Expose** — a 256-entry tone curve, `1 − exp(−density · gain)`, built from
   the accumulator's own coverage. This keeps `expf` out of the per-pixel loop.
5. **Dither** — ordered Bayer 8×8 into the 1-bit framebuffer.
6. **Present** — one DMA transfer of 3,362 bytes, VCOM toggling each time.

```
firmware/
  main.cpp        render pipeline, drift, dither, frame loop
  fasttrig.h/cpp  1024-entry sine LUT
  sharp_lcd.h/cpp panel driver; framebuffer lives inside the DMA transmit buffer
probe/            panel-geometry prober
tools/hex2uf2.py  Intel HEX → UF2
```

The framebuffer is interleaved into the SPI transmit buffer, so a refresh is one
DMA transfer with no copying.

### Budget

|  | |
|---|---|
| Frame | 100 ms (10 fps) |
| Compute | ~65 ms |
| SPI transfer | ~13 ms |
| RAM | 88 KB of 232 KB |
| Flash | 52 KB of 811 KB |

Timings were measured over serial before the accumulator was added; that pass is
estimated at 1–2 ms and has not been re-measured. Current draw has **never been
measured** — the 7–10 mA / 10–14 h figures in `handoff/HANDOFF.md` §6 are
calculations. Put a meter on it before trusting them.

---

## Things that turned out to be wrong

The design notes in `handoff/HANDOFF.md` were written before anything was built.
Several points did not survive contact with the hardware. They are recorded here
because each one produces a plausible-looking but wrong result.

**The panel is 144 × 168 portrait, not 168 × 144.** Same pixel count, axes
swapped. At the wrong geometry every line is 21 bytes instead of 18, which
shears the whole stream into structured noise that still animates convincingly.
`probe/` exists to settle this in one flash.

**Fixed point does not work for this map.** §7 calls it mandatory. It isn't the
bit depth that fails — it's the uniform grid: a chaotic orbit on a uniformly
quantised state space collapses onto short spurious cycles. Worst-case coverage
over a 120-frame sweep:

| | worst coverage |
|---|---|
| double (reference) | 14.1% |
| **float + LUT** | **16.5%** |
| Q16 + LUT | 0.15% |
| Q24 + LUT | 0.11% |

Going from 24 to 32 bits does not help. The real performance problem §7
identifies is libm's `sinf`, and a lookup table solves that on its own — the
M4F does single-precision multiply-add in one cycle.

**An identical seed every frame does not stop the boiling.** With the parameters
frozen the render is bit-identical (0.00% pixel churn), so the advice is
followed. But the map is chaotic: once parameters move even slightly the orbit
decorrelates within ~200 iterations and lands on a completely different set of
pixels. The shape barely changes; which pixels are hit changes wholesale.
Ordered dither cannot help, because it is faithfully rendering a genuinely
different density buffer each frame. Temporal accumulation is the fix — 4.9×
less flicker while keeping 78% of the long-range morph.

**Auto-exposure must be derived from the buffer it is applied to.** Computing
the tone curve from the current frame while applying it to an 8-frame average
makes a coverage dip from 20% to 2% drive ink from 6.6% down to 0.7% — a
near-whiteout for one frame. Measuring the accumulator instead holds it at
7.2% → 6.2%.

**Short verification sweeps lie.** This one cost the most time, twice:

- A 600-frame sweep passed parameter sets whose coverage never dropped below
  45%. Run to 4000 frames — the slowest drift cycles every ~1755 — the same
  sets collapsed to 0.3%.
- An 80-point sample of a parameter's drift box passed 16 candidate attractors.
  At 1000 points, 10 of them collapsed, several below 1%.

Every set shipped here is checked twice: 1000 points across its drift box for
degeneracy, and 600 frames for ink stability. The second check matters
independently — one set passed the box test but swung between 7.2% and 11.5%
ink, which is the pale-frame flicker wearing a different hat.

---

## Tuning

All in `firmware/main.cpp`:

| Constant | Effect |
|---|---|
| `RATE[]` | animation speed. Flicker is flat from 4× to 16×, so there is headroom |
| `AMP` | how far parameters roam. Verified at 0.03 and 0.05; 0.08 contains collapses |
| `ACC_SHIFT` | smoothing, in frames (`3` = 8). Higher is calmer but slower to respond |
| `ITERS` | orbit density vs frame time. 40k works but leaves no headroom |
| `MARGIN` | border around the image, in pixels of panel consumed |
| `SETS[]` | the attractor roster — verify any addition both ways |

Framing orientation is derived from the chosen parameter set at boot rather than
hardcoded, because a fixed quarter-turn was right for one set and silently wrong
for the next, leaving the image jammed against two edges.

---

## Status

Working: panel driver, fixed-geometry render, drift, dither, per-boot seeding,
UF2 build and flash.

Not done: DMA double-buffering (there is enough headroom without it), current
measurement, enclosure and mounting.
