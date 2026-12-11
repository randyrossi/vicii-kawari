# Kawari 1.20 validation bench

One native C64 program that checks the Kawari 1.20 extended features: 124
automated cases with exact expected values, plus eleven graphics screens to
check by eye. It is meant as a regression suite: run it on a board (or in the
Kawari VICE fork) before and after a firmware change and compare the results.

The automated cases cover: identity and capability bytes, extension
activation, the VRAM ports (increment, decrement, wrap, index addition), the
overlay registers, all 64 KB of VRAM, the UMUL/UDIV/SMUL/SDIV maths unit, VRAM
fill and copy, DRAM/VRAM DMA in all four CIA banks, the 2bpp and 4bpp blitter
(every raster operation, transparency and sub-byte alignment), RGB and
extended palettes, the composite luma/phase/amplitude registers, hires sprite
collisions, enhanced sprites and the optional 6502 co-processor. Every case and its ID is in [docs/CASES.md](docs/CASES.md);
[docs/FEATURES.md](docs/FEATURES.md) lists every 1.20 feature and how it is
(or should be) verified.

Cases that need a feature the board doesn't report in its capability bytes
(hires modes, RGB palette, configurable luma, co-processor, enhanced sprites)
are skipped, not failed.

The summary screen shows the bench version (`VERSION 2026-12-11B`); it is set
by `BENCH_VERSION` in `tools/build.py`.

## Running it

Build it (below), or use a prebuilt copy, then:

```basic
LOAD"KAWARI-TEST",8,1
RUN
```

or load `build/kawari-test.prg` with any PRG loader and `RUN` (it starts at
SYS 2064). Use a fresh boot at normal CPU speed. The bench is a diagnostic: it
overwrites all of VRAM, main RAM, the CIAs and the interrupt vectors, so reset
before loading other software.

The result screen appears after the automated cases. **Counts and IDs are
hex.** Green border: every case that ran passed. Red: at least one failed.
Yellow: unsupported or stopped. STATE `01` means the run completed, `02` means
no Kawari 1.20 was found, `03` means an operation timed out (the bench stops
rather than issue more commands to a stuck engine). FIRST FAIL gives the ID of
the first failed case.

Press SPACE to step through the graphics screens:

1. 80-column text: generated font, blink, underline, reverse and alternate font.
2. 640x200 cell-colour bitmap: eight repeating bit patterns and 16 cell colours.
3. 320x200x16: 16 bars and a single-pixel ruler in the bottom 16 lines.
4. 640x200x4: four repeating colours and a single-pixel ruler.
5. 160x200x16: 16 bars and a single-pixel ruler.
6. Enhanced multicolor: eight palettes, interleaved narrow and wide cells.
7. A solid 24x21 sprite over the packed 320-mode pattern.
8. RGB palette change: colour 1 changes from violet to white everywhere.
9. Composite palette change (standard 40-column text, brown border): 16 bars
   in the start-up colours; colour 1 gets new luma, phase and amplitude and
   turns from white to a saturated colour, if CAP_LO bit 4 (configurable
   luma) is set.
10. Enhanced sprites (grey border), if CAP_HI bit 1 is set: eight sprites over
    a black text screen, each showing pixel values 0-7 in 3-pixel bands
    (0 is transparent). Sprite n has colour register n, so each starts at a
    different extended palette. Sprites 0-3 are normal size, 4-7 expanded.
11. The same enhanced sprites over a 320x200x16 bitmap of 8-pixel stripes
    (orange border), if hires is also present. They must look as on screen
    10, with the stripes showing through the transparent band.

Without hires (CAP_LO bit 7), screens 1-8 and 11 are skipped and SPACE goes
straight to screen 9. Without enhanced sprites, screens 10-11 are skipped. The last SPACE
restores the summary and the starting RGB/extended/composite palettes. The bench never
unlocks SPI, writes flash, saves to EEPROM, or changes the video standard or
output sync. [docs/HARDWARE.md](docs/HARDWARE.md) is a run sheet for hardware
testing, including how to read back every failure record.

## Enhanced sprites

Cases `76`-`7C` need CAP_HI bit 1. Apart from the register read-back they use
sprite/sprite collisions, so they give an exact result on real hardware with
no camera: sprite 0 has an empty plane 0 and overlaps a solid sprite 1, so
`$D01E` shows a collision only if sprite 0's planes 1 and 2 were fetched.
They check that plane 1 alone and plane 2 alone make a pixel opaque, that the
plane base is the full 9 bits (`$E1` bit n + `$E8+n`), that a sprite with its
multicolour bit set is fetched the legacy way, and that a deactivate clears
`SPRITE_ENH` but keeps the bases, as `vicii.v` does. `7B` and `7C` (which
also need hires) repeat the plane 1 and plane 2 checks with the 320x200x16
bitmap and the 80-column text mode on, so the plane fetches have to share
video RAM with the hires display; the planes sit above the 32000-byte bitmap.
Screens 10 and 11 show the colours over text and over a bitmap;
`check_visuals.py` checks both pixel by pixel.

## Early 1.20 builds

The first 1.20 images (flashed before 10 Dec 2026) have two problems the
bench works around, both fixed in the re-released 1.20.

**Case 02 fails.** Case 02 switches the extensions off (`$80` to `$D03F`),
checks that a port write is ignored, then unlocks again with a plain `VIC2`.
On the first 1.20 build the "2" left `extra_regs_activation_ctr` at 3 and "V"
only advanced the counter from 0, so after a deactivate the second unlock
never completed (fixed by #49 and `407ea64`). After case 02 the bench unlocks
the robust way (any other byte to `$D03F` first, which clears the counter,
then `VIC2`) and runs every other case, so a board with this bug otherwise
gets a full result. The bench also unlocks that way at start-up, so it works
after another program has switched the extensions off.

**Capability byte order.** The first 1.20 images return CAP_LO bit-reversed,
and never set the configurable-luma bit (`CONFIGURABLE_LUMA` vs
`CONFIGURABLE_LUMAS`); `014f9d2` and `f2fabf5` fix this. In the correct order
bit 5 is unused and always 0, but in the reversed order it is "composite", so
when bit 5 is set the bench reverses the byte, sets bit 4 (every official 1.20
build has configurable luma) and gates on that. The summary then shows the
corrected byte followed by `OLD` and the raw byte, for example
`DC 01 OLD 33` on a Mini (MAINLH). Without this a Mini on the early build
skipped every hires, blitter and composite case.

## Building

Python 3.10 or newer:

```sh
python3 -m pip install -r requirements.txt
make            # or: python3 tools/build.py
```

`py65` assembles the generated 6502 source; the PRG itself has no
dependencies. The build writes `build/kawari-test.prg`, a 35-track
`build/kawari-test.d64`, monitor symbols (`build/symbols.vs`), a manifest with
the PRG's SHA-256, the complete generated assembly, and `docs/CASES.md`.
Expected values are computed in Python independently of any emulator (for
example the blitter cases use a pixel-array model). Program and data must stay
below `$C000`; the builder checks this, and checks that the DRAM DMA test
pages can't overwrite the case that is running.

## Running it in VICE

`tools/run_vice.py` runs the PRG in a Kawari `x64sc` (headless build) with
monitor breakpoints, saves the result buffer and screenshots, and decodes it:

```sh
python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --visuals
python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --standard ntsc
python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --media d64
python3 tools/check_visuals.py build/vice-pal-prg
```

With a VICE that has `-VICIIkawaricolor` (vicii-kawari-vice `main` since
`691bec1`), `--color rgb|yuv` passes it, writes to
`build/vice-<standard>-<media>-<color>` and accepts only the other scheme's
palette case (`6C` or `75`) as a skip:

```sh
for c in rgb yuv; do
  python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --color $c --visuals
  python3 tools/check_visuals.py build/vice-pal-prg-$c --color $c
done
```

It exits 1 unless every case passed (with `--color`, the other scheme's
palette case may skip). VICE `main` at `2c4169e` passes every case except
`7A` (it keeps `SPRITE_ENH` through a deactivate); older builds and the
differences they had are listed in
[docs/VICE-RESULTS.md](docs/VICE-RESULTS.md).
`check_visuals.py` compares the 320/640/160 packed modes, the sprite, the
palette changes and both enhanced sprite screens pixel by pixel against the programmed
pattern. Screenshots
need the headless palette refresh (vicii-kawari-vice PR #8).

## Result buffer

`$C000-$C7FF` in main RAM holds the raw results. Header:

| Offset | Meaning |
|---|---|
| 0..3 | `4B 57 54 01` (`KWT`, format 1) |
| 4 | State: 0 running, 1 complete, 2 unsupported, 3 timeout |
| 5 / 6 / 7 | Pass / fail / skip counts |
| 8 / 9 | Firmware major / minor |
| 10 / 11 | Capabilities low / high |
| 12 / 13 | Overlay chip model / initial `$D034` read |
| 14 / 15 | Current case ID / completed record count |
| 16 / 17 | Raw CAP_LO as read / 1 if it was in the early 1.20 order and corrected |
| 32 onward | Eight bytes per case, in manifest order |

Each record is: ID, status, expected byte, actual byte, address (LE), sub-index
(LE). Status: 1 pass, 2 fail, 3 skip, 4 timeout, 0 not run. Only the first
mismatch in a case is kept. For array checks the address is the base and the
sub-index is the offset; full-VRAM checks give the VRAM address as the
sub-index; register checks give the register; overlay checks give the overlay
index.

## Results so far

| Target | Result |
|---|---|
| Kawari VICE `main` at `2c4169e` (PAL, NTSC, D64; rgb and yuv) | 122 pass, 1 fail (`7A`), 1 skip (the other colour scheme's palette case) |
| Kawari 1.20 core on a Turbo Chameleon 64 V1 (with enhanced sprites) | 123 pass, 0 fail, 1 skip (`75`, no composite); screens 10 and 11 match the VICE captures |
| Real Kawari boards, first 1.20 build | case 02 fails as above (MAINLH, and a board reporting `$DE/$01`) |
| Real Kawari boards, re-released 1.20 | full runs with this version pending |
