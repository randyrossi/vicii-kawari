Back to [README.md](../README.md)

# Extra Features

In addition to being compatible with a genuine VIC-II, VIC-II Kawari adds a number of new features.

## Extra Registers

Registers 0xd02f - 0xd03f are hidden until the extra registers are activated. This prevents existing software from unintentionally triggering them. While hidden, 0xd03f reads 0xff like any unused VIC-II register.

### Activating

1. Write the four bytes "VIC2" (86, 73, 67, 50) to the activation port 0xd03f, in that order with no other write to 0xd03f in between.
2. Write 0 to 0xd03f. Once activated, 0xd03f is the VIDEO_MEM_FLAGS register, so this clears any port function, overlay or persist flag a previous program left set.
3. Read 0xd03f back. If it is 0, the extra registers are active. If it is anything else (0xff on a genuine VIC-II or a locked Kawari), they are not and the program must not use them.

Step 3 is the only way to know that activation worked. The four writes are harmless on a genuine VIC-II, but they are also silently ignored there, and on a Kawari with lock bit jumper #2 removed (see Hardware Locks).

Notes:

* The sequence must be the last four writes to 0xd03f. Any other byte restarts the match, and a "V" always starts a new one, so it is safe to simply write the whole sequence again.
* It is safe to perform the procedure when the extra registers are already active. In that case the four bytes land in VIDEO_MEM_FLAGS (the final "2" turns on the registers overlay and auto decrement on port 1), so do not skip step 2.
* Activation survives a CPU reset. It is only cleared by a power cycle or by deactivating.
* Activation only makes the registers visible. Their contents (video memory pointers, index registers, video modes) are whatever the previous program left, so initialize the ones you use.

#### BASIC
    10 POKE 53311,ASC("V")
    20 POKE 53311,ASC("I")
    30 POKE 53311,ASC("C")
    40 POKE 53311,ASC("2")
    50 POKE 53311,0
    60 IF PEEK(53311)<>0 THEN PRINT "KAWARI NOT DETECTED":END

#### 6510 ASSEMBLY
    LDA #86 ; 'V'
    STA $d03f
    LDA #73 ; 'I'
    STA $d03f
    LDA #67 ; 'C'
    STA $d03f
    LDA #50 ; '2'
    STA $d03f
    LDA #0
    STA $d03f
    LDA $d03f
    BNE not_detected ; not a Kawari, or extensions are locked

NOTE: Assemblers and compilers targeting the C64 may translate character literals to PETSCII, which turns 'V', 'I' and 'C' into different bytes. Use the numeric values.

### Deactivating

1. Put the chip back into a state legacy software expects. Deactivating hides the registers but does not reset them, and the hires registers are only reset by a CPU reset while the extra registers are active. At a minimum turn hires off (VIDEO_MODE1) if it was turned on.
2. Write 0x80 (BIT 8 set, all other bits clear) to 0xd03f. The other bits of this write are still stored in VIDEO_MEM_FLAGS, so writing exactly 0x80 also clears the port functions, overlay and persist flags.
3. Read 0xd03f back. It reads 0xff once the registers are hidden.

After this, registers 0xd02f - 0xd03f behave as on a genuine VIC-II until the activation procedure is performed again.

#### BASIC
    10 POKE 53311,128
    20 IF PEEK(53311)<>255 THEN PRINT "DEACTIVATE FAILED"

#### 6510 ASSEMBLY
    LDA #$80
    STA $d03f

NOTE: On older firmware prior to 1.20, the first "VIC2" after a deactivate (or after an aborted partial sequence) is ignored and the read back in step 3 of the activation procedure is 0xff. Programs that must run on such firmware can repeat the activation procedure once before giving up. The disks/util/tests/reactivate test checks this behavior.

### Extra Registers Table

REG    | Name | Description
-------|------|-------------
0xd02f | OP_1_HI/RESULT_HH | Math Operand 1 HI on write, Result 31-25
0xd030 | OP_1_LO/RESULT_HL | Math Operand 1 LO on write, Result 24-16
0xd031 | OP_2_HI/RESULT_LH | Math Operand 2 HI on write, Result 15-8
0xd032 | OP_2_LO/RESULT_LL | Math Operand 2 LO on write, Result 7-0
0xd033 | OPERATOR/OPERATOR_FLAGS | Math Operator on write, Operation Flags on read
0xd034 | SPI_REG | SPI Programming Register / Status Register
0xd035 | VIDEO_MEM_1_IDX | Video Memory Index Port A (RAM only)
0xd036 | VIDEO_MEM_2_IDX | Video Memory Index Port B (RAM only)
0xd037 | VIDEO_MODE1 | See below
0xd038 | VIDEO_MODE2 | See below
0xd039 | VIDEO_MEM_1_LO | Video Memory Addr Lo Port A
0xd03a | VIDEO_MEM_1_HI | Video Memory Addr Hi Port A
0xd03b | VIDEO_MEM_1_VAL | Video Memory Read/Write Value Port A
0xd03c | VIDEO_MEM_2_LO | Video Memory Addr Lo Port B
0xd03d | VIDEO_MEM_2_HI | Video Memory Addr Hi Port B
0xd03e | VIDEO_MEM_2_VAL | Video Memory Read/Write Value Port B
0xd03f | VIDEO_MEM_FLAGS | Video Memory Op Flags (see below)

### Math Operations

VIC-II Kawari has signed and unsigned multiply and divide operations which can eliminate expensive loops on the CPU and achieve the same result.  All math operands are 16-bit.

OPERATOR    | Value | Description
------------|-------|-------------
U_MULT      | 0     | Unsigned multiply OP_1 * OP_2
U_DIV       | 1     | Unsigned divide OP_1 / OP_2
S_MULT      | 2     | Signed multiply OP_1 * OP_2
S_DIV       | 3     | Signed divide OP_1 / OP_2

OPERATION   | Result Format
------------|--------------
U_MULT      | 32-bit unsigned in RESULT_HH RESULT_HL RESULT_LH RESULT_LL
U_DIV       | 16-bit remainder in RESULT_HH RESULT_HL, 16-bit quotient in RESULT_LH RESULT_LL
S_MULT      | 32-bit signed in RESULT_HH RESULT_HL RESULT_LH RESULT_LL
S_DIV       | 16-bit remainder in RESULT_HH RESULT_HL, 16-bit quotient in RESULT_LH RESULT_LL

OPERATOR_FLAGS | Description
---------------|------------
1              | Div By Zero

## SPI Programming Register / Status Register ($d034)

This register is used by config/flash programs to update the FPGA bitstream. The SPI register is not enabled unless it is first POKEd with the sequence 'S','P','I'.

On Write:

Bit          | Bit 8=0                | Bit 8=1
-------------|------------------------|-------------
Bit 1        | Flash SPI Select Line  | Bulk Flash Op
Bit 2        | SPI Clock Line         | Bulk Flash Op
Bit 3        | SPI Data Out Line      | Bulk Flash Op
Bit 4        | EEPROM SPI Select Line | Bulk Flash Op
Bit 5        | Unused                 | Bulk Flash Op
Bit 6        | Unused                 | Bulk Flash Op
Bit 7        | Unused                 | Bulk Flash Op
Bit 8        | 0=Set SPI Lines, 1=Bulk SPI Operation

Bulk Flash Op | Operation
--------------|------------
0000001       | BULK WRITE
0000010       | BULK READ

### For bulk flash operations
    24 bit Flash Address = { VIDEO_MEM_1_IDX, VIDEO_MEM_1_HI, VIDEO_MEM_1_LO }
    16 bit VMEM Address = { VIDEO_MEM_2_HI, VIDEO_MEM_2_LO }

Bulk flash operations always operate on 16k pages.

On Read:

Bit          | Bit 8=0
-------------|---------
Bit 1        | Spi Data In Line
Bit 2        | Bulk Flash Operation Busy
Bit 3        | Bulk Flash Operation Verify Error
Bit 4        | SPI Lock Status
Bit 5        | Extensions Lock Status
Bit 6        | Persistence Lock Status
Bit 7        | Unused
Bit 8        | Unused

## Hardware Locks

Jumper | Name | Function
-------|------|---------
1 | SPI Lock | OPEN=ALLOW SPI PROGRAMMING, SHORT=DISALLOW SPI PROGRAMMING
2 | Extensions Lock | OPEN=DISALLOW EXTENSIONS, SHORT=ALLOW EXTENSIONS
3 | Persistence Lock | OPEN=DISALLOW PERSISTENCE, SHORT=ALLOW PERSISTENCE

Pin 1 - SPI Lock must be OPEN for flash updates to work.

Pin 2 - Extensions Lock can be left OPEN to prevent any access to extra extensions. This effectively turns VIC-II Kawari into a normal 6567/6569 chip with no extra features accessible.

Pin 3 - Persistence Lock can be left OPEN to prevent overwriting existing saved settings (rasterlines, colors, hdmi/vga/settings, etc). (Chip model is exempt from this lock)

## Video Memory

VIC-II Kawari adds 64k of video memory to the C64. This memory can be directly accessed by VIC-II Kawari for new graphics modes and indirectly by the 6510 CPU. The registers 0xd039-0xd03f are used to read/write from/to video memory. (This space can also be used to store code but it would have to be copied back to main memory to be executed by the CPU.)

VIDEO_MEM_FLAGS | Description
----------------|-------------
BIT 1,2  | PORT 1 FUNCTION <br>0=NONE<br>1=AUTO INC<br>2=AUTO DEC<br>3=DMA
BIT 3,4  | PORT 2 FUNCTION <br>0=NONE<br>1=AUTO INC<br>2=AUTO DEC<br>3=DMA
BIT 5    | Persist busy status flag (see below)
BIT 6    | Extra 256 registers overlay at 0x0000 Enable/Disable
BIT 7    | Persist Flag (see below)
BIT 8    | Deactivate Extra Registers

When BIT 7 is 1, changes to some registers (like color palette, composite luma, phase, amplitude, etc) will be persisted to the EEPROM and restored on reboot. Each register change must be written to the EEPROM which may not be able to keep up with many register changes back to back. To avoid lost changes, the 6502 should check BIT 5 and make sure it is 0 before attempting to set the next register. For boards that do not support persistence, BIT 7 has no function and BIT 5 is always 0.  If BIT 7 is not enabled, BIT 5 can be ignored.

VIDEO_MODE1 | Description
------------|------------
BIT 3-1     | CHAR_PIXEL_BASE
BIT 4       | HIRES ALLOW BADLINES ON LORES MODES (0=no, 1=yes)
BIT 5       | HIRES ENABLE
BIT 8-6     | HIRES MODE (when hires enabled) or LEGACY ENHANCED MODE (when hires disabled)

HIRES MODE | Description
-----------|------------
000 | 80 Column Text
001 | 640x200x16 8x8 color cells (low color nibble=foreground, d020 background)
010 | 320x200x16
011 | 640x200x4
100 | 160x200x16

LEGACY ENHANCED MODE | Description
-----------|------------
000 | No legacy enhancements enabled
111 | Enhanced multicolor character mode (see Extended Palette Indices)

VIDEO_MODE2 | Description
------------|------------
BIT 1-4     | MATRIX_BASE
BIT 5-8     | COLOR_BASE


## Color Memory
For the 80 column text mode, each byte stores color information as well as display attributes.

BIT        | Description
-----------|-------------
1-4        | 16 color index
5          | blink (every 32 frames)
6          | underscore
7          | reverse video
8          | alt char set

## Hires Enable
This bit must be 1 for any of the hi-resolution modes to be visible.  When enabled, bit 4 of VIDEO_MODE1 will determine whether badlines normally generated by the 40 column mode are enabled/disabled. When disabled, it is as though the DEN bit is set to 0.

## Hires Mode
These bit controls the hires video mode.

HIRES MODE | Description
-----------|-------------
000        | 80 Column Text 16 Colors (4K CharDef, 2K Matrix, 2K Color)
001        | 640x200 Bitmap 16 Colors (16K Bitmap, 2K Color - 8x8 color cells)
010        | 320x200 Bitmap 16 Color (32K Bitmap, packed pixels, 2 pixels per byte)
011        | 640x200 Bitmap 4 Color (32K Bitmap, packed pixels, 4 pixels per byte)
100        | 160x200 Bitmap 16 Color (16K Bitmap, packed pixels, 2 pixels per byte)

### Mode 000 : 80 Column Text

Base Pointer    | Description                                     | Range             | Restrictions
----------------|-------------------------------------------------|-------------------|------------------
CHAR_PIXEL_BASE | Points to a 4k block with character ROM data    | XXXXX000-XXXXX111 | lower 32k only
MATRIX_BASE     | Points to a 2k block for 80x25 character matrix | XXXX0000-XXXX1111 | lower 32k only
COLOR_BASE      | Points to a 2k block for 80x25 color matrix     | XXXX0000-XXXX1111 | lower 32k only

    This works much like 40 column text mode except matrix bytes are fetched on both HIGH and LO
    PHI cycles giving 80 bytes per line:

    VC (11 bit matrix counter, repeats for 8 rows)
    RC (3 bit row counter : 0-7)

    Color Fetch Addr (15): COLOR_BASE(4) | VC(11)
    Matrix Fetch Addr (15):  MATRIX_BASE(4) | VC(11)
    Char Pixel Fetch Addr (15): CHAR_PIXEL_BASE(3) | CASE_BIT(1) | CHAR_NUM(8) | RC(3)

    There are no 'badlines' in hires modes since the video memory is dual port and can be accessed by hires pixel sequencer and the CPU at the same time.  However, yscroll will still trigger a reset of the row counter as it does in the legacy modes. (NOTE: Badlines for hires modes can be enabled/disabled. See BIT 4 of VIDEO_MODE1 register.  If disabled, an additional 6% (approximately) worth of 6510 cycles / frame becomes available for the CPU.)

### Mode 001 : 640x200 16 color

Base Pointer    | Description                                     | Range             | Restrictions
----------------|-------------------------------------------------|-------------------|--------------
CHAR_PIXEL_BASE | Unused                                          |                   |
MATRIX_BASE     | Points to a 16k block 640x200 pixel data        | XXXXXX00-XXXXXX11 |
COLOR_BASE      | Points to a 2k block for 80x25 color matrix     | XXXX0000-XXXX1111 | lower 32k only

    Pixel data represents either forground color (determined by cell color) or background color. One
    byte is fetched each half cycle giving 80 bytes per line.

    FVC (14 bit counter)
    Color Fetch Addr (15): COLOR_BASE(4) | VC(11)
    Pixel Fetch Addr (16): MATRIX_BASE[1:0](2) | FVC

### Mode 010 : 320x200 16 color

Base Pointer    | Description                                     | Range             | Restrictions
----------------|-------------------------------------------------|-------------------|--------------
CHAR_PIXEL_BASE | Unused                                          |                   |
MATRIX_BASE     | Points to a 32k block 320x200 packed pixel data | XXXXXXX0-XXXXXXX1 |
COLOR_BASE      | Unused                                          |                   |

    Two bytes are fetched each half cycle giving 160 bytes each line. But each pixel color is
    defined by a nibble (16 colors) so we get 2 pixels per byte, or 320 pixels each line.

    FVC (15 bit counter)
    Pixel Fetch Addr (16) : MATRIX_BASE[0](1) | HVC

### Mode 011 : 640x200 4 color

Base Pointer    | Description                                     | Range             | Restrictions
----------------|-------------------------------------------------|-------------------|--------------
CHAR_PIXEL_BASE | Unused                                          |                   |
MATRIX_BASE     | Points to a 32k block 640x200 packed pixel data | XXXXXXX0-XXXXXXX1 |
COLOR_BASE      | Color bank                                      | XXXXXX00-XXXXXX11 |

    Two bytes are fetched each half cycle giving 160 bytes each line. But each pixel color is
    defined by a 2 adjacent bits (4 colors), so we get 4 pixels per byte, or 640 pixels each line.
    The bank of 4 colors within the available 16 are determined by the lower 2 bits of COLOR_BASE.

    HVC (15 bit counter)
    Pixel Fetch Addr (16) : MATRIX_BASE[0](1) | HVC

### Mode 100 : 160x200 16 color

Base Pointer    | Description                                     | Range             | Restrictions
----------------|-------------------------------------------------|-------------------|--------------
CHAR_PIXEL_BASE | Unused                                          |                   |
MATRIX_BASE     | Points to a 16k block 160x200 pixel data        | XXXXXX00-XXXXXX11 |
COLOR_BASE      | Unused                                          |                   |

    One byte is fetched each cycle giving 80 bytes each line. But each pixel color is
    defined by a nibble (16 colors) so we get 2 pixels per byte, or 160 pixels each line.
    byte is fetched each half cycle giving 80 bytes per line.

    FVC (14 bit counter)
    Pixel Fetch Addr (16): MATRIX_BASE[1:0](2) | FVC

## Sprite Collisions in Hires Modes

Sprites are available in all hires modes and are still positioned in the legacy 320x200 coordinate space (the top left pixel of the display window is sprite X=24, Y=50). The same registers and interrupt bits are used for collisions as on a stock VIC-II.

REG    | Name                         | Notes
-------|------------------------------|-------------------
0xd01e | Sprite to sprite collision   | No change in hires modes
0xd01f | Sprite to background collision | Background is hires pixel data when HIRES ENABLE is set
0xd019 | Interrupt status             | Value 2 = sprite to background, value 4 = sprite to sprite
0xd01a | Interrupt enable             | Value 2 = sprite to background, value 4 = sprite to sprite

### Sprite to Sprite Collisions

There is no difference in any hires mode. Sprite to sprite collisions depend only on sprite pixels and behave exactly as they do on a stock VIC-II regardless of the HIRES ENABLE bit or HIRES MODE.

### Sprite to Background Collisions (v1.20+)

When the HIRES ENABLE bit of VIDEO_MODE1 is set, sprite pixels are tested against the hires pixels being displayed instead of the legacy 40 column/bitmap graphics data. When HIRES ENABLE is not set, behavior is identical to a stock VIC-II and the contents of video memory have no effect. The bit is evaluated as each pixel is drawn, so if HIRES ENABLE is changed part way down the frame (a raster split), a sprite collides with whichever graphics are being shown on each of its raster lines.

What counts as a foreground pixel depends on the hires mode:

HIRES MODE | Description      | A pixel is foreground (collides) when
-----------|------------------|-------------------------------------
000        | 80 Column Text   | The character pixel bit is 1 (see attribute notes below)
001        | 640x200 16 color | The pixel bit is 1. The color of the 8x8 cell makes no difference.
010        | 320x200 16 color | The pixel's color index is not equal to the background color (lower nibble of $d021)
011        | 640x200 4 color  | The pixel's color, including the color bank from COLOR_BASE, is not equal to the background color (lower nibble of $d021)
100        | 160x200 16 color | The pixel's color index is not equal to the background color (lower nibble of $d021)

For the packed pixel modes (010, 011, 100) $d021 is not used to draw anything but it selects the one color that sprites pass over without colliding. Changing $d021 changes which pixels collide.

Attributes in 80 column text mode:

* Reverse video inverts the test. Pixels with a bit of 0 in a reversed cell are foreground and pixels with a bit of 1 are not.
* All pixels on the last row (row 7) of an underlined cell are foreground.
* Blink is ignored. A blinking character collides the same way whether it is currently visible or not.
* The cursor is ignored.

Other notes:

* Triggering and clearing is the same as a stock VIC-II. A bit is set in $d01f for each sprite that collides and stays set until $d01f is read. Reading $d01f clears it. The interrupt status bit (value 2 in $d019) is set only by the first collision after $d01f was last read, so $d01f must be read to re-arm the interrupt.
* The sprite to background priority register ($d01b) has no effect on whether a collision is detected.
* In the 640 pixel wide modes (001, 011) and 80 column text mode, there are two hires pixels under each sprite pixel. A sprite pixel collides if either one of them is foreground.
* In 320x200 16 color mode (010), pixels are displayed half a sprite pixel (one 640 pixel) to the right of sprite pixel boundaries. A single 320 pixel therefore lies under two adjacent sprite pixels and collides with both, and the last pixel on a line extends half a sprite pixel beyond the right edge of the display window.
* Nothing outside the display window (the top, bottom, left or right borders in 40 column / 25 row mode) is ever foreground, no matter what $d021 is set to.
* disks/util/tests/sprcoll is a test program that checks all of the above.

## Accessing Video Memory

### Writing to video memory from main DRAM using auto increment

    LDA <ADDR
    STA VIDEO_MEM_1_LO
    LDA >ADDR
    STA VIDEO_MEM_1_HI
    LDA #1               ; Auto increment port 1
    STA VIDEO_MEM_FLAGS
    LDA #$55
    STA VIDEO_MEM_1_VAL  ; write $55 to video mem ADDR

    Sequential writes will auto increment the address:

    LDA #$56
    STA VIDEO_MEM_1_VAL  ; write $56 to ADDR+1
    LDA #$57
    STA VIDEO_MEM_1_VAL  ; write $57 to ADDR+2
    (...etc)

    * video mem hi/lo pairs will wrap as expected

### Reading from video memory into main DRAM using auto increment

    LDA <ADDR
    STA VIDEO_MEM_1_LO
    LDA >ADDR
    STA VIDEO_MEM_1_HI
    LDA #1               ; Auto increment port 1
    STA VIDEO_MEM_FLAGS
    LDA VIDEO_MEM_1_VAL  ; read the value

    Sequential reads will auto increment the address:

    LDA VIDEO_MEM_1_VAL ; read from ADDR+1
    LDA VIDEO_MEM_1_VAL ; read from ADDR+2
    (...etc)

    * video mem hi/lo pairs will wrap as expected

### Performing a move within video memory (CPU)

Here is an example of moving memory within video RAM using the CPU.
(A much more efficient way using block copy is shown below).

    LDA <SRC_ADDR
    STA VIDEO_MEM_1_LO
    LDA >SRC_ADDR
    STA VIDEO_MEM_1_HI

    LDA <DEST_ADDR
    STA VIDEO_MEM_2_LO
    LDA >DEST_ADDR
    STA VIDEO_MEM_2_HI

    LDA #5               ; Auto increment port 1 and 2
    STA VIDEO_MEM_FLAGS

    LDA VIDEO_MEM_1_VAL  ; read from src
    STA VIDEO_MEM_2_VAL  ; write to dest

    Sequential read/writes will auto increment/decrement the address as above.

### Using video mem pointers with an index

Sometimes, it may be more convenient to use an index when porting code to use VIC-II Kawari extended video memory.  This is useful if replacing indirect indexed addressing.

For example, the code:

    LDY #20
    LDA #00
    STA $fc
    LDA #04
    STA $fd
    LDA ($fc),y

Can be replaced with:

    LDY #20
    LDA #00
    STA VIDEO_MEM_1_LO
    LDA #04
    STA VIDEO_MEM_1_HI
    STY VIDEO_MEM_1_IDX
    LDA VIDEO_MEM_1_VAL

NOTE: VIDEO_MEM_?_IDX only applies to RAM access, not the extended register
      overlay area between 0x00 - 0xff described below.

## DMA Functions

You can perform high speed copy/fill operations by setting the vmem port 1 and 2 functions to DMA. NOTE: Both port 1 and 2 must be configured for DMA.

REG    | Name       | Meaning
-------|------------|--------------
0xd039 | VIDEO_MEM_1_LO | Dest Lo Byte
0xd03a | VIDEO_MEM_1_HI | Dest Hi Byte
0xd03c | VIDEO_MEM_2_LO | Src Lo Byte
0xd03d | VIDEO_MEM_2_HI | Src Hi Byte
0xd035 | VIDEO_MEM_1_IDX | Num Bytes Lo (Copy)
0xd036 | VIDEO_MEM_2_IDX | Num Bytes Hi (Copy)
0xd03b | VIDEO_MEM_1_VAL | Perform DMA Function (on write)
0xd03e | VIDEO_MEM_2_VAL | Unused

Perform DMA Function Value| Meaning
--------------------------|--------------
1  | Copy VMEM src to VMEM dest (start to end)
2  | Copy VMEM src to VMEM dest (end to start)
4  | Fill VMEM dest (See below)
8  | Copy DRAM src\* to VMEM dest
16 | Copy VMEM src to DRAM dest\*
32 | Set Blit Src Info
64 | Set Blit Dst Info & Execute
128| Unused

\* The upper 2 bits of all DRAM src/dest addresses are controlled by the CIA chip. That is, DRAM accesses for DMA transfers will point to the same 16k bank the CIA chip points the VIC to. The upper two bits of all DRAM addresses specified in the registers above are effectively ignored.

### DMA IRQ (firmware 1.16 or higher)

When extra registers are enabled, an additional IRQ control bit is available in 0xD01A and status bit in 0xD019 (firmware v1.16 or higher). Enabling the control bit 4 (value 16) will raise an interrupt with the CPU and the interrupt routine located at $314/$315 will be executed.  Clear the interrupt by writing bit 4 (16) to the IRQST register as you would other types of interrupts.

This is an alternative method for detecting when the DMA operation is complete. It avoids polling which can waste CPU cycles that could used for other operations while the DMA transfer is in progress.  The polling method is used in samples below.  However, the IRQ method is more flexible as you are able to chain multiple DMA operations together with no wasted CPU cycles.

Register | Name | 7 | 6 | 5 | 4  | 3 |  2 |  1 | 0
---------|------|---|---|---|----|---|----|----|---
D019     |IRQST |IRQ|   |   |IDMA|ILP|IMMC|IMBC|IRST
D01A     |IRQEN |   |   |   |EDMA|ELP|EMMC|EMBC|ERST

### VMEM to VMEM Copy Example (DMA)

        LDA <SRC_ADDR
        STA VIDEO_MEM_1_LO
        LDA >SRC_ADDR
        STA VIDEO_MEM_1_HI

        LDA <DEST_ADDR
        STA VIDEO_MEM_2_LO
        LDA >DEST_ADDR
        STA VIDEO_MEM_2_HI

        LDA #15               ; Port 1 copy src, Port 2 copy dest
        STA VIDEO_MEM_FLAGS

        LDA #00
        STA VIDEO_MEM_1_IDX
        LDA #02
        STA VIDEO_MEM_2_IDX   ; 512 bytes

        LDA #1
        STA VIDEO_MEM_1_VAL   ; Perform copy (start to end)

    polldone
        LDA VIDEO_MEM_2_IDX   ; wait for done
        bne polldone

* Copy is finished when VIDEO_MEM_1_IDX == 0 && VIDEO_MEM_2_IDX == 0
* These values do not change while copy is performed so just checking
  one value that started as not 0 for 0 is sufficient to indicate done.
* 8 bytes are moved each 6510 cycle.
* Max copy is 65535 bytes

NOTE: Since firmware 1.16, DMA copy operation can use the overlay regs
as a destination (not a source). This is meant to quickly swap in
palettes without having to use the CPU.

The following table estimates the number of bytes that can be moved
if move operations are restricted to non-graphics raster lines. (NOTE:
move can be invoked any time.)

Chip    | Non visible gfx lines | Cycles / line | Bytes Copied / Frame
--------|-----------------------|---------------|---------------------
6569    | (312-200) = 112       | 63            | 63\*112\*8 = 56448
6567R8  | (262-200) = 62        | 65            | 65\*62\*8 = 32240
6567R56A| (261-200) = 61        | 64            | 64\*61\*8 = 31232

### VMEM Fill (DMA)

REG    | Name           | Meaning
-------|----------------|--------------
0xd039 | VIDEO_MEM_1_LO | Start Lo Byte
0xd03a | VIDEO_MEM_1_HI | Start Hi Byte
0xd035 | VIDEO_MEM_1_IDX | Num Bytes Lo
0xd036 | VIDEO_MEM_2_IDX | Num Bytes Hi
0xd03c | VIDEO_MEM_2_LO  | Byte for fill
0xd03d | VIDEO_MEM_2_HI  | Unused
0xd03b | VIDEO_MEM_1_VAL | 4 = Perform fill with byte stored in VIDEO_MEM_2_LO
0xd03e | VIDEO_MEM_2_VAL | Unused

### Fill Example

        LDA <DST_ADDR
        STA VIDEO_MEM_1_LO
        LDA >DST_ADDR
        STA VIDEO_MEM_1_HI

        LDA #15               ; Port 1 DMA, Port 2 DMA
        STA VIDEO_MEM_FLAGS

        LDA #00
        STA VIDEO_MEM_1_IDX
        LDA #02
        STA VIDEO_MEM_2_IDX   ; 512 bytes

        LDA #ff               ; Byte for fill
        STA VIDEO_MEM_2_LO

        LDA #4
        STA VIDEO_MEM_1_VAL   ; Perform fill

    polldone
        LDA VIDEO_MEM_2_IDX   ; wait for done
        bne polldone

* Fill is finished when VIDEO_MEM_1_IDX == 0 && VIDEO_MEM_2_IDX == 0
* These values do not change while copy is performed so just checking
  one value that started as not 0 for 0 is sufficient to indicate done.
* 32 bytes are filled each 6510 cycle.
* Max fill is 65535 bytes

The following table estimates the number of bytes that can be filled
if fill operations are restricted to non-graphics raster lines. (NOTE:
fill can be invoked any time.)

Chip    | Non visible gfx lines | Cycles / line | Bytes Filled / Frame
--------|-----------------------|---------------|---------------------
6569    | (312-200) = 112       | 63            | 63\*112\*32 = 225792
6567R8  | (262-200) = 62        | 65            | 65\*62\*32 = 128960
6567R56A| (261-200) = 61        | 64            | 64\*61\*32 = 124928

### DRAM to VMEM copy example (DMA)

        LDA <VMEM_SRC_ADDR  ; vmem src
        STA VIDEO_MEM_1_LO
        LDA >VMEM_SRC_ADDR
        STA VIDEO_MEM_1_HI

        LDA <DRAM_DST_ADDR  ; dram dest
        STA VIDEO_MEM_2_LO
        LDA >DRAM_DST_ADDR
        STA VIDEO_MEM_2_HI

        LDA #0
        STA VIDEO_MEM_1_IDX
        LDA #4
        STA VIDEO_MEM_2_IDX ; size 1k

        LDA #15               ; Port 1 op DMA, Port 2 op DMA
        STA VIDEO_MEM_FLAGS

        LDA #8                ; Perform DMA op 
        STA VIDEO_MEM_1_VAL

    polldone
        LDA VIDEO_MEM_2_IDX   ; wait for done
        bne polldone

### VMEM to DRAM copy example (DMA)

        LDA <DRAM_SRC_ADDR  ; dram src
        STA VIDEO_MEM_1_LO
        LDA >DRAM_SRC_ADDR
        STA VIDEO_MEM_1_HI

        LDA <VMEM_DST_ADDR  ; vmem dest
        STA VIDEO_MEM_2_LO
        LDA >VMEM_DST_ADDR
        STA VIDEO_MEM_2_HI

        LDA #0
        STA VIDEO_MEM_1_IDX
        LDA #4
        STA VIDEO_MEM_2_IDX   ; size 1k

        LDA #15               ; Port 1 op DMA, Port 2 op DMA
        STA VIDEO_MEM_FLAGS

        LDA #16               ; Perform DMA op 
        STA VIDEO_MEM_1_VAL

    polldone
        LDA VIDEO_MEM_2_IDX   ; wait for done
        bne polldone

* VIC-II Kawari uses idle graphics fetch cycles (as well as idle cycles) to perform DRAM to VMEM or VMEM to DRAM transfers. On raster lines less than 51 and greater than 250 (i.e when graphics fetches are in idle state), at least 40 bytes will be transfered each raster line. The actual number depends on the chip model since there are 2-4 additional idle cycles. When graphics fetches are not in idle state (i.e. usually in the visible gfx region) only 2-4 bytes are transfered each raster line.  Rough calculations on the number of bytes that can be transfered per second are provided below.

Chip    | Idle RL             | Active RL | Bytes/Idle RL | Bytes/Active RL| Bytes / Frame 
--------|---------------------|-----------|---------------|----------------|---------------
6569    | 50 + (312-250) = 112| 200       | 42            | 2              | 5104
6567R8  | 50 + (262-250) = 62 | 200       | 44            | 4              | 3528          
6567R56A| 50 + (261-250) = 61 | 200       | 43            | 3              | 3223          

* If badlines are suppressed (i.e turn off the den bit), then all raster lines can transfer the maximum number of bytes and the transfer rate is much higher.  By turning off the low-res VIC modes, transferring memory from DRAM to VMEM can be as high as 13k/Frame.

## Blitter

The blitter modifies graphics data in a region of video memory (dest) using data in another region of video memory (source) according to the specified operation (rasterOp).  Video mem flags for both ports 1 & 2 functions must be set to DMA (3) for the blitter to execute. The blitter only operates on the extended video ram (VRAM), not DRAM.

The base pointer for the source and destination must be specified as well as the source and destination stride. The source and destination coordinates (x,y) of a rectangle (w,h) must also be specified.  For both 320x200x16 and 640x200x4 resolutions, the stride is 160.  However, you can keep an off-screen bitmap of any stride if needed. It is up to the caller to ensure the stride is sufficient to contain the width of the rectangle. Pixel depth is always determined by the current resolution in VIDEO_MODE1 (bits 6-7). The blitter only works with bitmap modes 160x200, 320x200 or 640x200.  Using the blitter with other modes is undefined behavior.  The caller may check 0xd03d == 0 to determine whether the blitter operation is complete. (or use IRQ in v1.16+, see below)

### Operating the blitter is as follows:

1. Set the blitter source rectangle information
2. Set the blitter destination rectangle information, raster operation + flags and execute
3. Check 0xd03d == 0 for done (or use IRQ - v1.16+)

### Setting Blitter Source Info

Register| Param | Description
--------|-------|------------
0xd02f | Width Hi | The rectangle width hi byte (only lowest 2 bits are valid)
0xd030 | Width Lo | The rectangle width lo byte
0xd031 | Height Hi | The rectangle height hi byte (only lowest 2 bits are valid)
0xd032 | Height Lo  | The rectangle height lo byte
0xd035 | Src Ptr Hi Byte | The base pointer to bitmap data (hi byte)
0xd036 | Src Ptr Lo byte | The base pointer to bitmap data (lo byte)
0xd039 | Src X Lo Byte | The x coordinate for the rectangle (lo byte)
0xd03a | Src X Hi Byte | The x coordinate for the rectangle (hi byte)
0xd03c | Src Y Lo Byte | The y coordinate for the rectangle
0xd03d | Src Stride | The source bitmap stride
0xd03b | Set | Set blitter src with value of 32

### Setting Blitter Dest Info & Execute

Register| Param | Description
--------|-------|------------
0xd02f | Blit Flags | Flags and Raster operation (See below)
0xd030 | Unused |
0xd031 | Unused | 
0xd032 | Unused | 
0xd035 | Dst Ptr Hi Byte | The base pointer to bitmap data (hi byte)
0xd036 | Dst Ptr Lo byte | The base pointer to bitmap data (lo byte)
0xd039 | Dst X Lo Byte | The x coordinate for the rectangle (lo byte)
0xd03a | Dst X Hi Byte | The x coordinate for the rectangle (hi byte)
0xd03c | Dst Y Lo Byte | The y coordinate for the rectangle
0xd03d | Dst Stride | The destination bitmap stride
0xd03b | Set Reg | Set blitter dst and perform blit op with value of 64

### Blitter flags

8765 |4|3|2|1
-----|-|-|-|-
index| transparency bit| raster operation

If set, the transparency bit tells the blitter to consider any pixel with a color index specified by bits 8-5 as transparent.  The raster operation is fixed to DST = SRC in that case.  Note that in 640x400x4 mode, only bits 5&6 matter since ther are only 4 colors per pixel.

### Raster Operations

Value | Description
------|------------
0 | DST = SRC
1 | DST = SRC OR DST
2 | DST = SRC AND DST
3 | DST = SRC XOR DST
4-7 | Unused

### Additional Notes

There is no clipping of rectangles.  The rectangles must be within the bounds of the bitmap region.

The estimated bandwidth of blitter operations is 4 pixels per 6510 cycle.  The table below shows how many pixels / frame can be copied/movied if blitter operations are restricted to run outside visible graphics region.

Chip    | Non visible gfx lines | Cycles / line | Pixels Moved / Frame
--------|-----------------------|---------------|---------------------
6569    | (312-200) = 112       | 63            | 63\*112\*4 = 28224
6567R8  | (262-200) = 62        | 65            | 65\*62\*4 = 16120
6567R56A| (261-200) = 61        | 64            | 64\*61\*4 = 15616

NOTE: You can invoke the blitter any time and you can likely get a slightly higher bandwidth by starting operations before the raster line reaches the last visible graphics line. However, care must be taken to avoid altering visible graphics region where the scanline currently is to avoid tearing.

## Extra Registers Overlay

When BIT 6 of the VIDEO_MEM_FLAGS register is set, the first 256 bytes of video RAM is mapped to extra registers for special VIC-II Kawari functions.

### All registers

Location | Name | Since | Description | Capability Requirement | Can be saved?
---------|------|-------|-------------|------------------------|---------------------
0x00 - 0x03 | MAGIC BYTES | 1.4 | EEPROM Magic Bytes | N/A | Y
0x04 | DISPLAY_FLAGS | 1.4 | See below | NONE | Y
0x05 | EEPROM_BANK | 1.4 | EEPROM Bank | HAVE_EEPROM | N
0x06 | DISPLAY_FLAGS2 | 1.12 | See below | HAVE_EEPROM | Y
0x07 | CFG_VERSION | 1.12 | See below | HAVE_EEPROM | N
0x1f | CHIP_MODEL | 1.4 | Chip Model Select (0=6567R8, 1=6569R3, 2=6567R56A, 3=6569R1) | NONE | Y
0x20 - 0x2b | CPU_* | 1.20 | 6502 co-processor control/status (WITH_CPU_COPROC only) | NONE | N
0x2c - 0x3f | UNUSED | 1.4 | Unused | NONE | N/A
0x40 - 0x7f | PAL_RGB | 1.4 | 4x16 array of RGBx (4th byte unused) | CONFIG_RGB | Y
0x80 | BLACK_LEVEL | 1.4 | Composite black level (0-63) | CONFIG_COMPOSITE | Y
0x81 | BURST_AMPLITUDE | 1.4 | Composite color burst amplitude (1-15, 0 = no color burst) | CONFIG_COMPOSITE | Y
0x83 | VERSION_MAJOR | 1.4 | Firmware major version (e.g. 1 for v1.20) - Read Only | NONE | N/A
0x84 | VERSION_MINOR | 1.4 | Firmware minor version, a binary number (e.g. 20 for v1.20) - Read Only | NONE | N/A
0x85 | CURSOR_LO | 1.4 | Hires Cursor lo byte | HIRES_MODES | N/A
0x86 | CURSOR_HI | 1.4 | Hires Cursor hi byte | HIRES_MODES | N/A
0x87 | CAP_LO    | 1.4 | Capability Bits lo byte (Read Only)| NONE | N/A
0x88 | CAP_HI    | 1.4 | Capability Bits hi byte (Read Only)| NONE | N/A
0x89 |           | Unused | Unused  | NONE | N/A
0x8a - 0x8f | Reserved | 1.4 | Reserved | NONE | N/A
0x90 - 0x9f | VARIANT_NAME | 1.4 | Variant Name | NONE | N/A
0xa0 - 0xaf | LUMA_LEVELS | 1.4 | Composite luma levels for colors (0-63) | CONFIG_COMPOSITE
0xb0 - 0xbf | PHASE_VALUES | 1.4 | Composite phase values for colors (0-255 representing 0-359 degrees) | CONFIG_COMPOSITE | Y
0xc0 - 0xcf | AMPL_VALUES | 1.4 | Composite amplitude values for colors (1-15, 0 = no modulation) | CONFIG_COMPOSITE | Y
0xd0 - 0xdf | EXTENDED_PALETTE_INDICES | 1.20 | Extended palette indices (see Extended Palette Indices) | HIRES_MODES | N
0xe0 | SPRITE_ENH | 1.20 | Enhanced sprite enable bits, one per sprite (see [ENHANCED_SPRITES.md](ENHANCED_SPRITES.md)) | ENHANCED_SPRITES | N
0xe1 | SPRITE_ENH_BASE_MSB | 1.20 | Bit 8 of the enhanced sprite plane base of each sprite, one bit per sprite (see [ENHANCED_SPRITES.md](ENHANCED_SPRITES.md)) | ENHANCED_SPRITES | N
0xe2 - 0xe7 |   | UNUSED | Unused | NONE | N/A
0xe8 - 0xef | SPRITE_ENH_BASE0 - SPRITE_ENH_BASE7 | 1.20 | Low 8 bits of the enhanced sprite plane base of sprites 0 - 7. Planes 1 and 2 of a sprite are in video memory at ((base + sprite pointer) & 511) * 128 (see [ENHANCED_SPRITES.md](ENHANCED_SPRITES.md)) | ENHANCED_SPRITES | N
0xf0 - 0xff |   | UNUSED | Unused | NONE | N/A

### RGB Color Registers (For DVI/VGA)

VIC-II Kawari has a configurable color palette. The 16 colors can be selected from a palette of 262144 colors by specifying three 6-bit RGB values. (The upper 2 bits in each byte are ignored).  The RGB palette is located at 0x40 in the extended registers page.

### HSV Color Registers (For luma/chroma)

Colors generated by the luma/chroma generator can be modified by changing registers 0xa0-0xaf (luma levels), 0xb0-0xbf (hue/phase angles) and 0xc0-0xcf (saturation/amplitude).  Luma levels are 6 bit values (0-63).  Phase angles are 0-255 (representing 0-359 degrees). Amplitudes are 4 bit values (0-15).  (NOTE: Blanking levels below 8 may not be accepted by some TV's/monitors and any color luma value should be at or above the blanking level or the CRT may lose sync.)

### Extended Palette Indices

An enhancement to the legacy multicolor character mode (ECM=0, BMM=0, MCM=1), since 1.20. A cell's color nibble selects one of 8 palettes of 4 color indices instead of using $D021-$D023 and the nibble's own color, so any cell can use any of the 16 colors. Everything else is unchanged from the legacy mode: character fetches, sprites, priority and collisions (foreground is pixel values 10 and 11 in 2x wide cells and set pixels in 1x wide cells).

The mode is active when all of these are true:

* Kawari extensions are activated ("VIC2" written to 0xd03f)
* HIRES ENABLE is 0 and LEGACY ENHANCED MODE is 111 (write 0xe0 to VIDEO_MODE1, 0xd037)
* The VIC-II is in multicolor character mode (0xd016 bit 4 set, 0xd011 bits 5 and 6 clear)

In C parlance, the palettes are:

    int4_t extended_palette[8][4]

They are extra registers 0xd0-0xdf, read and written through the extra register overlay like any other extra register (0xd03f = 0x20, 0xd03a = 0, register number in 0xd039, value in 0xd03b). Two bytes per palette:

Register | Low nibble | High nibble
---------|------------|------------
0xd0 + 2*p | extended_palette[p][0] | extended_palette[p][1]
0xd1 + 2*p | extended_palette[p][2] | extended_palette[p][3]

They are 0 after reset and are not saved to the EEPROM, so a program must set them every time it starts.

As in the legacy mode, bit 3 of the cell's color nibble selects 2x wide or 1x wide pixels. In both cases p = color nibble & 0x7.

For 2x wide pixels (color nibble bit 3 set), each pair of character bits selects an entry:

    Char pixel value 00 : extended_palette[p][0]
    Char pixel value 01 : extended_palette[p][1]
    Char pixel value 10 : extended_palette[p][2]
    Char pixel value 11 : extended_palette[p][3]

For 1x wide pixels (color nibble bit 3 clear), each character bit selects an entry:

    Char pixel value 0 : extended_palette[p][0] (background)
    Char pixel value 1 : extended_palette[p][1] (foreground)
    // entries 2 and 3 are unused

Notes:

* 0xd021-0xd023 are not used for character cells while the mode is active. The border (0xd020) and sprites are unaffected.
* A cell with color nibble 0 and all bits clear shows extended_palette[0][0], so that entry is the color of an otherwise empty screen.
* 2x wide and 1x wide cells with the same low 3 bits share a palette: 1x wide cells use its entries 0 and 1.
* To use different palettes in the same cell position over time, or more than 8 palettes on screen, rewrite the registers (for example on a raster interrupt).
* A working example and automated test is in `tests/enhanced-mc` of the top level Kawari directory (`enhmc.s`). The mode is simulated by `vicii-kawari-vice`.

#### General Notes

Any register above 0x1f is a 'per-chip' register. If it is persisted to EEPROM, it will be persisted only for the chip specified in eeprom_bank. Any register 0x1f or less is a 'cross-chip' register and will be applied to all chip models at boot.

#### Notes on Timing Registers

NOTE: The RGB based video timing registers are not available in unless the bitstream was generated with configurable timing. This feature was meant to test different values during development and was not meant as an end-user feature. These registers will likely be removed once the final timings are determined.

Blanking start values are absolute values compared to the native resolution.

VBLANK is compared to raster line (vertical) and HBLANK to xpos (horizontal) internal counters.

NTSC HBLANK and VBLANK can range from 0-255

PAL HBLANK start ranges from 0-255

PAL VBLANK start ranges from 256-511 (represented by 0-255)

For VGA, Front Porch, Sync Pulse Width and Back Porch are durations and are added cumulatively to blank start. (Hence, Visible End = Blank Start and Visible Start = Blank Start + Front Porch + Sync Pulse Width + Back Porch)

Care must be taken so that no value exceeds the resolution.  For PAL, VBLANK + FPORCH + SPULSE + is expected to be less than 311 but BPORCH is expected to cross 311.

For composite output, color burst and sync pulses begin/end are hard coded to NTSC or PAL video standards and are relative to blank start.

### Other Registers

DISPLAY_FLAGS| Function
-------------|-------
Bit 1        | Raster lines visible(1) or invisible(0) for RGB/DVI modes
Bit 2        | Use native y resolution for DVI/RGB modes rather than double (1=15khz, 0=31khz)
Bit 3        | Use native x resolution for DVI/RGB modes rather than double (1=native, 0=doubled)
Bit 4        | Enable CSYNC on HSYNC pin (VSYNC held low)
Bit 5        | RGB VSync Polarity (0=active low, 1=active high)
Bit 6        | RGB HSync Polarity (0=active low, 1=active high)
Bit 7        | External switch state (0=not inverting saved chip, 1=inverting saved chip)
Bit 8        | Enable/disable max luma on first pixel for each rasterline (composite out only)

* Double x resolution is required for 80 column mode or any hires mode.
* If CSYNC is enabled, polarity is controlled by HSync Polarity

DISPLAY_FLAGS2| Function
-------------|-------
Bit 1        | NTSC 50 Enable/Disable
Bit 2        | Unused
Bit 3        | Lumacode Enable/Disable
Bit 4        | Unused
Bit 5        | Unused
Bit 6        | Unused
Bit 7        | Unused
Bit 8        | Unused

CAP_LO|Description
------|--------
Bit 1 | Has analog RGB out
Bit 2 | Has digital RGB out (DVI)
Bit 3 | Has composite out (LUMA/CHROMA)
Bit 4 | Has configurable RGB palette
Bit 5 | Has configurable Luma/Chroma/Amplitude
Bit 6 | Unused
Bit 7 | Has configuration persistance
Bit 8 | Has hires modes available

CAP_HI|Description
------|--------
Bit 1 | Has 6502 co-processor
Bit 2 | Has enhanced sprites (see [ENHANCED_SPRITES.md](ENHANCED_SPRITES.md))
Bit 3-8 | Reserved

### Variant Name

The extra register overlay area 0x0090 - 0xd09f is used to identify the Kawari variant name. This is a max 16 byte null terminated PETSCII string.  All forks should change this to something other than 'main' if they plan on releasing a bitstream. See [FORKING.md](FORKING.md)

## 6502 Co-Processor (WITH_CPU_COPROC)

When the bitstream is built with `WITH_CPU_COPROC`, VIC-II Kawari contains a
second CPU: an Arlet Ottens 6502 that executes directly out of the 64K extended
video RAM. It shares video RAM port A with the 6510/DMA/blitter under automatic
arbitration, so there is no hold bit to raise before starting a DMA and existing
software is unaffected. Registers 0x20-0x2b control it.

REG    | Name | Description
-------|------|-------------
0x20 | CPU_START_LO | Start (reset) vector low byte
0x21 | CPU_START_HI | Start (reset) vector high byte
0x22 | CPU_CTRL | b0 RESET (1 = held in reset), b1 IRQ, b2 NMI, b3 HOLD
0x23 | CPU_A | Accumulator (read only)
0x24 | CPU_X | X index (read only)
0x25 | CPU_Y | Y index (read only)
0x26 | CPU_SP | Stack pointer (read only)
0x27 | CPU_P | Flags NV-BDIZC (read only)
0x28 | CPU_PC_LO | Program counter low (read only)
0x29 | CPU_PC_HI | Program counter high (read only)
0x2a | CPU_STATUS | b0 running, b1 held, b2 stalled by DMA/blitter (read only)
0x2b | CPU_SPEED | Access rate divider: 0 = fastest, 1..3 progressively slower

The co-processor starts held in reset. A typical hand-off is:

        LDA #$20        ; VIDEO_MEM_FLAGS: enable the extra register overlay (bit 6)
        STA $d03f

        LDA #$20        ; overlay address of CPU_START_LO
        STA $d039       ; VIDEO_MEM_1_LO
        LDA #<PROG      ; PROG is the co-processor entry point
        STA $d03b       ; VIDEO_MEM_1_VAL -> CPU_START_LO

        LDA #$21        ; overlay address of CPU_START_HI
        STA $d039
        LDA #>PROG
        STA $d03b       ; CPU_START_HI

        LDA #$22        ; overlay address of CPU_CTRL
        STA $d039
        LDA #$00
        STA $d03b       ; clear RESET: co-processor starts at PROG

        ; then poll CPU_STATUS (overlay 0x2a) for it to finish
    poll
        LDA #$2a
        STA $d039
        LDA $d03b       ; CPU_STATUS
        ...

Like every other extra register these live in the **overlay** and are reached
through the video memory port mechanism, with overlay mode enabled via bit 6 of
VIDEO_MEM_FLAGS. They are *not* directly at `$d020`-`$d02b`. VIDEO_MEM_1_HI must
stay 0 because the overlay is only the first 256 bytes of video memory.

Notes:

* The co-processor's 16-bit address space maps **directly onto the 64K of
  video RAM**. Zero page and stack live in video RAM 0x0000-0x01ff.
* While the extra-registers overlay is enabled (`VIDEO_MEM_FLAGS` bit 6) the
  6510 sees the extended registers at 0x0000-0x00ff but the co-processor still
  sees raw RAM there.
* Video RAM `$fffc`/`$fffd` are the co-processor's reset vector and are
  supplied from CPU_START_LO/HI rather than from RAM (shadowed).
* `$fffa/$fffb` are the co-processors NMI vector
* `$fffe/$ffff` are the co-processors IRQ/BRK vector
* A co-processor bus cycle needs two `clk_dot4x` clocks, so it runs at roughly
  16 MHz with CPU_SPEED 0 - about 16x the 6510. It is stalled whenever a DMA,
  blit or fill is in progress, and briefly whenever the 6510 touches
  $d02f-$d03f.
* Port B, the hires scanout fetch, is never touched by the co-processor, so it
  cannot disturb the picture.
* The co-processor cannot reach the C64's DRAM, and it cannot write the extra
  registers, so it cannot start a DMA or blit itself.  This must be done via
  a custom mailbox implementation if required.

## Notes

The extra registers described here should remain functional across all VIC-II Kawari variants. This way, the main branch configuration utility will be able to at least query the variant name and version on any variant (as well as change video standard or other common features between variants).  Users will be able to at least identify what variant they are running even if they use the main branch config utility.  Also, programs can run a simple check routine that will run on all variants and can display a user friendly message indicating the wrong variant is installed.

# Notation

Bit   | Description | Value
------|-------------|------
Bit 1 | LSB | 1
Bit 2 |  | 2
Bit 3 |  | 4
Bit 4 |  | 8
Bit 5 |  | 16
Bit 6 |  | 32
Bit 7 |  | 64
Bit 8 | MSB | 128
