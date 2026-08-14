# Generative Brooch — Handoff

A wearable brooch: a SHARP Memory LCD driven by a XIAO nRF52840, showing a
slowly animated strange attractor. Everything is computed on-device from a seed
plus parameters — no stored bitmaps.

**Status:** built and working. Firmware is in `firmware/`, see the top-level
`README.md`.

> **This document was written before anything was built, and parts of it are
> wrong.** Sections corrected against the hardware are marked **[CORRECTED]**;
> the original claim is kept alongside, because each one produces a
> plausible-looking but wrong result and is easy to re-derive. §4 and §5 held up
> essentially in full. Still-unverified claims are marked **[UNMEASURED]**.

---

## 1. Target behaviour

- **Animated strange attractor** (Clifford or De Jong) at **~10 fps**.
- Parameters drift slowly along a curated path, so the cloud morphs continuously
  rather than jumping between unrelated images.
- Must survive **≥6 hours** on one charge. (Estimates say 10–14 h — see §6.)

---

## 2. Bill of materials

| Ref | Part | Notes |
|---|---|---|
| U1 | Seeed XIAO nRF52840 | 21 × 17.5 mm, Cortex-M4F, onboard BQ25100 charger |
| U2 | Adafruit SHARP memory LCD breakout | **144 × 168**, 1.3" — see below |
| BT1 | LiPo 100 mAh, 401230 | 4 × 12 × 30 mm |
| SW1 | SPDT slide switch | in series with BAT+ |
| C1, C2 | 10 µF + 100 nF | across VIN/GND at the display end |

**[CORRECTED] The panel is 144 wide × 168 tall, not the 168 × 144 originally
specified.** Same pixel count, axes swapped. At the wrong geometry every line is
21 bytes instead of 18, which desynchronises the whole SPI stream into
structured noise — and it still animates convincingly, so it does not read as a
geometry fault. `probe/` settles it in one flash by cycling candidate
resolutions until one renders a clean border.

**[CORRECTED]** The board in hand is also not the v1.1 breakout described here:
its silkscreen reads `DI`/`CLK` rather than `MOSI`/`SCLK`. Treat the revision,
and therefore the panel part number, as unconfirmed — the geometry above was
established empirically, not from a datasheet.

**[CORRECTED]** The board enumerates as **"Seeed XIAO nRF52840 Sense"**, not the
non-Sense variant specified. Irrelevant to this build — D7–D10 are identical
across variants and no IMU or microphone is used — but note that the Sense
*does* carry an accelerometer, so motion-triggered behaviour may be available
after all. The build uses the `Seeeduino:nrf52:xiaonRF52840Sense` FQBN.

---

## 3. Wiring

All display signals land on the **left pad row** of the XIAO, so only one row
needs soldering. Pads in physical order down that row:

```
VUSB   unused
GND  → U2 GND
3V3  → U2 VIN
D10  → U2 MOSI
D9   → U2 DISP     (optional, see §5)
D8   → U2 SCLK
D7   → U2 CS
```

Battery: BT1 to the **BAT+ / BAT− pads on the underside** of the XIAO, with SW1
breaking the + leg.

Schematic: `brooch-schematic.svg` (Rev B).

**[CORRECTED]** This board's silkscreen reads **DI / CLK**, not the SCLK / MOSI
described here. Same pins either way — but the mismatch is the first sign that
the breakout is not the revision this document assumes, which is what put the
panel geometry in doubt (§2).

Wiring itself was correct as specified and needed no changes.

---

## 4. Non-obvious: Adafruit 3502 / SHARP panel

These are the things that will cost you an evening if missed.

- **CS is ACTIVE HIGH.** The opposite of normal SPI. Idle it low, raise it for
  the whole transfer. Getting this wrong produces no output at all.
- **The bus is LSB-first.** Set `CONFIG.ORDER = LsbFirst` on the nRF52 SPIM, or
  `SPI_BITORDER_LSBFIRST` in Arduino. CPOL = CPHA = 0. Wrong bit order gives
  mirrored/garbled bytes that look like a corrupted framebuffer.
- **Clock ≤ 2 MHz.** The panel spec is around 1–2 MHz depending on part.
- **VCOM must keep alternating even when the image never changes**, or DC bias
  builds up in the panel and physically damages it. Required rate is roughly
  0.5–60 Hz. This is not optional and not a power optimisation.
- **EXTMODE is pulled LOW on the breakout** ⇒ software VCOM. You send the toggle
  bit in the SPI command byte; call `refresh()` at ≥1 Hz regardless of whether
  the image changed. To move VCOM to hardware, tie EXTMD high and drive EXTIN
  with a ~1 Hz square wave from a timer/PWM pin. **Verify the pull direction with
  a meter** — and note the board revision is unconfirmed (§2), so published
  guidance for any particular revision may not apply. Software VCOM works as
  described, so this is only worth chasing as a power optimisation.
- **The `3v3` pin is an OUTPUT** (the on-board regulator). Do not drive it. You
  *may* back-feed 3.3 V there and leave VIN open to bypass the LDO; marginal
  gain here.
- **The panel is write-only.** No readback, ever. Which is why D9/MISO is free.
- **The MCU holds the entire framebuffer**: 144 × 168 = **3,024 bytes**. Trivial
  against the nRF52840's 256 KB, but it means every update is a full-buffer push
  unless you use line-range updates.
- **DISP** blanks the panel in hardware without touching pixel memory — instant
  off/on, image preserved. It's pulled high on the board, so leaving it
  unconnected means "always on".
- Feeding XIAO 3V3 → U2 VIN puts the breakout's LDO in dropout. Harmless at
  these currents.

## 5. Non-obvious: XIAO nRF52840

- **D9 is the default MISO pin.** `SPI.begin()` claims it and configures it as an
  input, fighting any `digitalWrite`. Either call `pinMode(D9, OUTPUT)` *after*
  `SPI.begin()`, or configure the SPIM with `PSEL.MISO` disconnected so the
  peripheral never touches it. Safe to repurpose because the panel is write-only.
- **P0.14 / P0.31 battery reading**: P0.14 is `READ_BAT_ENABLE`, P0.31 is the ADC
  input. Keep P0.14 **LOW** to read. Setting it HIGH — especially while charging
  — can push P0.31 past its 3.6 V limit and destroy the pin. The divider draws
  ~2.3 µA continuously.
- **P0.13 (HICHG)** selects 50 mA vs 100 mA charge current. Leave it alone; the
  50 mA default is correct for a 100 mAh cell.
- **P0.17** is charge status (LOW while charging).
- **SW1 cuts BAT+ only**, so USB charging and flashing still work with the brooch
  switched off. Useful during development.
- Datasheet sleep figures are for the **bare nRF52840 module**, not this board.
  The XIAO carries a charger IC, battery divider and LEDs, so measured standby
  will be higher. Irrelevant for the animated mode (§6) but measure before
  trusting any long-idle estimate.
- The LFCLK/PWM peripherals run while the CPU sleeps — relevant if you later move
  VCOM to hardware.

---

## 6. Power budget

Animated mode is a **completely different regime** from a static image. Roughly
70–100% CPU duty at 64 MHz plus a panel refreshing at 10 Hz:

| | Estimate |
|---|---|
| Average current | **7–10 mA** |
| 100 mAh cell, usable | ~85 mAh |
| **Runtime** | **~10–14 h** |
| Requirement | 6 h ✓ (roughly 2× margin) |

That is ~2,000× the draw of a static-image design. Consequences:

- Deep sleep, EXTCOMIN hardware VCOM, boot-time optimisation and coin-cell pulse
  engineering are all **irrelevant here**. Don't spend effort on them.
- Levers if runtime falls short: **drop to 5 fps** (halves everything, still
  looks good on a morphing cloud), cut iteration count, or race-to-sleep at full
  clock rather than underclocking.
- All figures above are **calculated estimates, not measured**. First task after
  first light: put a meter on it.

**[UNMEASURED]** Still true — nothing here has been measured. The firmware does
hit 10 fps with ~65 ms compute and ~13 ms SPI per 100 ms frame, so the ~70–100%
CPU duty this section assumes is in the right region, but no meter has been on
it. Treat the runtime figure as unverified.

---

## 7. Firmware plan

**[CORRECTED] Fixed point is wrong for this map — use float state with a LUT
sine.** The diagnosis behind "fixed-point is mandatory" is half right: libm's
`sinf()` really is ~10× too slow, and a lookup table really does fix it. But the
*fixed point* half is actively harmful here.

A Clifford orbit is chaotic, and a chaotic orbit on a **uniformly quantised**
state space collapses onto short spurious cycles. Worst-case panel coverage over
a 120-frame parameter sweep:

| | worst coverage |
|---|---|
| double (reference) | 14.1% |
| **float + LUT** | **16.5%** |
| Q16 + LUT | 0.15% |
| Q24 + LUT | 0.11% |

Both fixed-point widths regularly dropped to a handful of lit pixels instead of
a cloud. Going from 24 to 32 bits does not help, because the problem is the
uniform grid, not its spacing. Float has a 24-bit mantissa on a non-uniform grid
and tracks the double reference closely — and the M4F does single-precision
multiply-add in one cycle, so nothing is lost by keeping it.

- **1024-entry sine LUT** with linear interpolation, taking *turns* rather than
  radians so callers fold `1/2π` into their own constants.
- **Float orbit state.** Measured: 28k iterations ≈ 65 ms/frame.
- 40k iterations works but leaves compute at 88 ms against a 100 ms frame. 28k
  costs nothing measurable — identical worst-case coverage, marginally better
  frame-to-frame smoothness.
- **Density buffer** at `uint8`/`uint16` per pixel, then tone-map and dither.
- **Ordered Bayer 8×8 dither, never random.** Ordered dither is deterministic in
  screen space, so unchanged regions stay pixel-identical frame to frame. Random
  dithering boils.
- **Identical seed and iteration count every frame.** Same start point, same
  count; only the parameters move.
  **[CORRECTED] This is necessary but nowhere near sufficient.** With the
  parameters frozen the render is genuinely bit-identical (0.00% pixel churn),
  so the advice does what it says. But the map is chaotic: once the parameters
  move even slightly, the orbit decorrelates within ~200 iterations and lands on
  a completely different set of pixels. The attractor's *shape* barely changes;
  which pixels are hit changes wholesale, and the panel boils. Ordered dither
  cannot help — it is faithfully rendering a genuinely different density buffer
  each frame.
- **[NEW] Temporal accumulation is what stops the boiling.** Fold each frame's
  density into an exponential moving average over ~8 frames and dither *that*,
  so the stable shape drives the output rather than one sample of it. Measured
  4.9× less frame-to-frame flicker while keeping 78% of the long-range morph.
- **[NEW] Derive auto-exposure from the buffer it is applied to.** Computing the
  tone curve from the current frame while applying it to the accumulator makes a
  coverage dip from 20% to 2% drive ink from 6.6% to 0.7% — a one-frame
  near-whiteout that reads as a flash. Measuring the accumulator instead holds
  the same frame at 7.2% → 6.2%.
- **Interpolate along curated parameter paths.** Random attractor parameters
  collapse to a fixed point surprisingly often. Walk slowly between known-good
  sets, run a coverage check each frame (fraction of pixels touched), and fall
  back to the previous parameters if it degenerates.
  **[CORRECTED] The fallback must not freeze the parameters** — holding them
  recomputes the same bad set forever and the animation never restarts. Advance
  the phase regardless and hold only the *image*. With a properly verified path
  the guard never fires at all, and a frozen frame reads as a stutter, so it is
  a backstop rather than a mechanism.
- **[NEW] Verify parameter paths at length, or they will lie to you.** This cost
  the most time of anything here, twice. A 600-frame sweep passed sets whose
  coverage never dropped below 45%; run to 4000 frames — the slowest drift
  cycles every ~1755 — the same sets collapsed to 0.3%. Separately, an 80-point
  sample of a drift box passed 16 candidate attractors, of which 10 collapsed at
  1000 points, several below 1%. Check both axes: coverage across the whole
  drift box for degeneracy, *and* a long run for ink stability. One set passed
  the box test but swung between 7.2% and 11.5% ink, which is the same pale-frame
  flicker in another guise.
- **DMA double-buffering**: 3,024 bytes at 2 MHz ≈ 12 ms, i.e. 12% of a 100 ms
  frame. Compute frame *n+1* into buffer B while buffer A transfers.
- If SPI gets tight, **interlace** — odd lines one frame, even the next. SHARP
  panels accept per-line updates.

- **[CORRECTED] Do not re-frame from per-frame min/max.** `plotOrbit` in the
  catalogue measures the orbit's extent each frame, which re-frames each frame
  and makes the whole cloud breathe. Use the map's analytic bounds instead —
  `|x| ≤ 1+|c|`, `|y| ≤ 1+|d|` — which drift smoothly as `c` and `d` do.
- **[NEW] Derive the framing orientation from the parameters, not a constant.**
  Which way round fills the panel depends on the attractor's aspect versus the
  panel's. A hardcoded quarter-turn was right for one parameter set and silently
  wrong for the next, leaving the image jammed against two edges with a 33px gap
  at the other two.

Reference implementations of both attractors (floating point, with the coverage
check and auto-exposure already worked out) are in
`1bit-pattern-catalogue.html` — see the `clifford` and `dejong` entries and the
`plotOrbit` helper. Port the maths, but keep it in float, and see the framing
caveat above.

---

## 8. First steps, in order

1. ~~Solder the left row + battery. Confirm the XIAO enumerates over USB.~~ Done.
2. ~~Get *anything* on the panel.~~ Done — but note a checkerboard would **not**
   have caught the geometry error, since a wrong line width still produces a
   plausible pattern. Use `probe/` instead: it cycles candidate resolutions and
   only the correct one draws a clean border.
3. ~~Add the 1 Hz VCOM toggle.~~ Done — `refresh()` toggles it every call, and is
   called every frame including frames where nothing was redrawn.
4. ~~Static Clifford attractor in floating point.~~ Done.
5. ~~Port to fixed point + LUT.~~ **Do not do this** — see §7. Float state with a
   LUT sine is the correct target. Frame time measured at ~65 ms for 28k
   iterations.
6. Parameter walk done. **DMA double-buffering not done** and not currently
   needed: 78 ms of the 100 ms frame is used, so there is ~22 ms spare.
7. **Measure actual current draw** and revise §6. Still outstanding.
8. Flashing: use the UF2 path (`./build-uf2.sh`, then drag onto the `XIAO-SENSE`
   volume). On macOS 26.5.1 serial DFU panics `com.apple.driver.usb.cdc` and
   reboots the host — twice, reproducibly, before the cause was found.

---

## 9. Open questions

Still open:

- Pull direction of EXTMD on this breakout — measure. Software VCOM works, so
  this is an optimisation, not a blocker.
- Actual measured standby and active current of this XIAO board.
- Which breakout revision and panel part number this actually is (§2).
- Mounting: pin back vs magnets; the breakout (≈45 × 40 mm) is roughly twice the
  glass area and sets the brooch footprint. A custom PCB with a bare panel would
  shrink it considerably, but that's a v2 concern.

Answered:

- ~~Whether 40k or 120k iterations looks better in motion at 10 fps.~~ 120k is
  not reachable — 28k already costs ~65 ms of a 100 ms frame. 28k looks good and
  is what ships; sparser genuinely does read better in motion, as predicted.

---

## 10. Files

In this directory:

- `brooch-schematic.svg` — Rev B, single-row wiring (still accurate)
- `1bit-pattern-catalogue.html` — 17 generative patterns with reference
  implementations, rendered at true 1-bit panel resolution

Built since, at the repository root:

- `README.md` — current state of the project; supersedes this document where
  they disagree
- `firmware/` — the brooch firmware
- `probe/` — panel-geometry prober
- `tools/hex2uf2.py`, `build-uf2.sh` — the UF2 build and flash path
- `flash.sh` — serial DFU; works on other hosts, panics macOS 26.5.1

## 11. References

- [Adafruit 3502 breakout guide](https://learn.adafruit.com/adafruit-sharp-memory-display-breakout)
- [SHARP Memory LCD programming app note](https://www.embeddedartists.com/wp-content/uploads/2018/06/Memory_LCD_Programming.pdf) — VCOM, DISP timing, line updates
- [XIAO nRF52840 wiki](https://wiki.seeedstudio.com/XIAO_BLE/) — pinout, battery circuit caveats
- [nRF52840 product specification](https://docs.nordicsemi.com/bundle/ps_nrf52840/page/keyfeatures_html5.html) — SPIM `CONFIG.ORDER`, `PSEL`
