# Hardware run sheet

## Record the configuration

Record date, tester, C64 motherboard revision, VIC model/video standard, CIA
models, Kawari PCB or Chameleon core release/commit, boot method, output type,
monitor/capture device, extensions/persistence/SPI lock states, and turbo state.
On Chameleon use normal speed and no USB polling while a test executes. Its
SDRAM, cache and real CIA/SID integration are not represented by this VICE core.

Use a fresh boot and load the bench as described in README.md. Record the PRG
SHA-256 from `build/manifest.json`, summary photo, counts, first failure ID, and
every visual photo (eleven screens with enhanced sprites, nine without). A VICE failure is not an expected hardware pass/fail:
use the specified behavior and compare the actual failure details.

## Acceptance steps

| Step | Action | Acceptance |
|---|---|---|
| 1 | Run native bench, wait for result screen | State 01, no unexpected skips, all applicable cases pass; every failure investigated against CASES.md |
| 2 | SPACE to 80-column screen; observe at least 2 seconds | 80 cells x 25 rows, stable edges; blink changes phase every 32 frames; underline/reverse/alternate font visible without corrupting other cells |
| 3 | SPACE to cell bitmap | Eight repeating byte patterns, full-width 640 pixels, 25 color rows, stable first/last cells |
| 4 | SPACE through three packed modes | 16 bars in 320/160 modes; four colors repeated in 640 mode; bottom 16 lines alternate fine ascending/descending color sequences; no duplicated/missing bytes |
| 5 | SPACE to enhanced multicolor | Alternating groups of eight narrow/wide cells; eight distinct palettes shared by matching low 3 color bits; no stock global-color restriction |
| 6 | SPACE to sprite screen | Solid sprite at logical display (80,50), 24x21 legacy pixels; pattern visible around it; no speckled or partial sprite |
| 7 | SPACE to changed palette | Every color-1 bar/ruler sample is white; other 15 colors unchanged |
| 8 | SPACE to composite screen (brown border; bar 9 is the same brown) | 40-column text, 16 solid bars in the board's start-up colors. With CAP_LO bit 4 (composite configurable), the color-1 bar (second from the left, after black) is no longer white but a mid-level saturated color, and nothing else changes; the picture keeps sync. Without bit 4 it stays white. Not meaningful on RGB/DVI output |
| 9 | SPACE to enhanced sprites (grey border), only if CAP_HI bit 1 is set | Black screen with eight sprites, four small on top and four double size below. Each shows eight 3-pixel bands: the leftmost band is transparent (black), the other seven are different solid colours, and each sprite's set of colours starts at a different point (a sprite in a single colour means its extra planes weren't used). Photo it. The next SPACE (if hires is present) shows the same sprites over purple and light green stripes with an orange border; they must look the same, with the stripes showing through the leftmost band. Photo that too |
| 10 | SPACE back to summary | Starting RGB/extended/composite palettes restored; counts unchanged |
| 11 | Reset/reload, repeat 10 times | Identical logical results; no intermittent port/cache/IRQ faults |
| 12 | PAL/NTSC and motherboard repeats | Record each combination separately; do not infer NTSC hardware behavior from emulator PAL/NTSC runs |

**Boards without hires** (CAP_LO bit 7 clear, e.g. a composite-only board that
reports `$33/$01`): the 67 hires cases and the RGB-palette case `6C` are
expected skips, and screens 1-8 are not shown. The first SPACE goes straight to
screen 9 and the next one returns to the summary. Case `75` (composite
luma/phase/amplitude readback) runs on such a board, so its expected summary is
SKIPPED `44` (68). A board with neither CAP_LO bit 3 nor bit 4 skips `6C` and `75`.
A board without enhanced sprites (CAP_HI bit 1 clear) also skips `76`-`7C`
(seven more) and never shows screens 10 and 11.

Use `FEATURES.md` for the remaining output, persistence, locks, cursor, collision
edge cases and long-term system compatibility procedures. Mark **NOT RUN** until
they have actually been performed. An unsupported connector/build option is
**N/A**, with its reason, rather than PASS.

## Retrieve every native failure

The complete binary buffer is main RAM `$C000-$C7FF`, not VRAM. With a debugger
or stopped Chameleon USB read, save exactly 2048 bytes before resetting. Avoid
USB reads during timing-sensitive execution; after the summary there is no
ongoing native test. See README.md for record layout.

If no memory-dump path is available, a warm reset often preserves this main RAM
buffer. Verify its signature first; if reset erased it, use a debugger or the
summary photo instead. These BASIC statements can print all non-pass records
after resetting to BASIC, provided the signature still reads 75,87,84,1:

```basic
10 PRINT PEEK(49152),PEEK(49153),PEEK(49154),PEEK(49155)
20 FOR I=0 TO PEEK(49167)-1
30 A=49184+8*I:S=PEEK(A+1)
40 IF S=1 THEN 70
50 PRINT "ID";PEEK(A);" STATUS";S;" EXP";PEEK(A+2);" GOT";PEEK(A+3)
60 PRINT "ADDR";PEEK(A+4)+256*PEEK(A+5);" INDEX";PEEK(A+6)+256*PEEK(A+7)
70 NEXT
```

These numbers are decimal; CASES.md uses hexadecimal IDs. Status 2 means FAIL,
3 SKIP, 4 TIMEOUT. For a large comparison, report address/base plus index and
expected/actual, not merely the total count. Keep emulator and hardware result
files separate so a hardware run cannot overwrite the reference evidence.

## Physical-only extensions

- **Outputs:** use a color-bar/crosshatch display and suitable scope/capture gear.
  Measure sync/frame rate, analog RGB or luma/chroma, DVI and Lumacode only where
  the physical board supplies them. A PNG establishes none of these voltages.
- **Persistence:** use the board's config utility, one reversible setting, busy
  polling and a cold boot; restore the original value and verify again.
- **Locks/reset:** power down before changing jumpers; test each documented
  lock and the board's optional reset connection independently.
- **Flash:** use official firmware tools and a verified board-specific image
  only during planned maintenance, with a recovery method. No generic scratch
  flash address is assumed or erased by this suite.
- **Compatibility:** run VIC-II timing regressions and representative software,
  then exercise real CIA IRQ/NMI, disk activity, SID playback and cartridge/REU
  activity while hires and the CPU are active. Keep performance measurements
  separate from logical correctness results.

The native run deliberately leaves CIA/CPU state under diagnostic control; it
does not promise a return to the program that launched it. Reset before using
ordinary software again.
