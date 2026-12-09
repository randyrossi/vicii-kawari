// Enhanced sprites test. See README.md in this directory and
// doc/ENHANCED_SPRITES.md
//
// Shows all 8 sprites as enhanced (3 bitplane) hires sprites, first
// over the legacy 40 column screen and then over a 320x200x16 hires
// bitmap. This is a visual test. Nothing is checked automatically.
//
// WHERE THE SPRITE DATA IS HELD
//
// Sprite n (0-7) uses sprite pointer $e4 + n. Plane 0 is ordinary
// sprite data at pointer * 64. The two extra planes are in Kawari
// video memory in the 128 byte block
//
//    e = (plane base of sprite n + pointer) & 511
//
// with plane 1 at e * 128 and plane 2 at e * 128 + 64. Sprites 0-3
// are given base $016 and sprites 4-7 base $112, which puts their
// blocks beyond the 32000 bytes used by a 32k hires bitmap in the
// first and the second 32k page of video memory:
//
//             plane 0 (bit 0)   block   plane 1 (bit 1)   plane 2 (bit 2)
//             C64 DRAM          e       video mem         video mem
//   sprite 0  $3900-$393e       $0fa    $7d00-$7d3e       $7d40-$7d7e
//   sprite 1  $3940-$397e       $0fb    $7d80-$7dbe       $7dc0-$7dfe
//   sprite 2  $3980-$39be       $0fc    $7e00-$7e3e       $7e40-$7e7e
//   sprite 3  $39c0-$39fe       $0fd    $7e80-$7ebe       $7ec0-$7efe
//   sprite 4  $3a00-$3a3e       $1fa    $fd00-$fd3e       $fd40-$fd7e
//   sprite 5  $3a40-$3a7e       $1fb    $fd80-$fdbe       $fdc0-$fdfe
//   sprite 6  $3a80-$3abe       $1fc    $fe00-$fe3e       $fe40-$fe7e
//   sprite 7  $3ac0-$3afe       $1fd    $fe80-$febe       $fec0-$fefe
//
// Each plane is 63 bytes, 3 bytes per row for 21 rows, exactly like
// legacy sprite data. Since the blocks are clear of both bitmaps this
// test can show a full bitmap from either page under the sprites.
#include <stdio.h>
#include <6502.h>
#include <peekpoke.h>

#include "util.h"
#include "kawari.h"
#include "hires.h"

#define NUM_SPRITES 8

// First sprite pointer
#define FIRST_PTR 0xe4

// 9 bit plane base of sprite n. See the table at the top.
#define BASE_0_3 0x016
#define BASE_4_7 0x112
#define PLANE_BASE(n) ((n) < 4 ? BASE_0_3 : BASE_4_7)
#define PLANE_BLOCK(n) ((PLANE_BASE(n) + FIRST_PTR + (n)) & 511)

#define PLANE0_ADDR(n) ((unsigned int)(FIRST_PTR + (n)) * 64)
#define PLANE1_ADDR(n) ((unsigned int)PLANE_BLOCK(n) * 128)
#define PLANE2_ADDR(n) ((unsigned int)PLANE_BLOCK(n) * 128 + 64)

#define SPRITE_PTRS 0x07f8

static struct regs r;

// Write one byte to video memory
static void vpoke(unsigned int addr, unsigned char value) {
   POKE(VIDEO_MEM_FLAGS, 0);
   POKE(VIDEO_MEM_1_IDX, 0);
   POKE(VIDEO_MEM_1_LO, addr & 0xff);
   POKE(VIDEO_MEM_1_HI, addr >> 8);
   POKE(VIDEO_MEM_1_VAL, value);
}

// Fill video memory using DMA
static void fill(unsigned int addr, unsigned int size, unsigned char value) {
   POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_DMA);
   POKE(VIDEO_MEM_1_LO, addr & 0xff);
   POKE(VIDEO_MEM_1_HI, addr >> 8);
   POKE(VIDEO_MEM_1_IDX, size & 0xff);
   POKE(VIDEO_MEM_2_IDX, size >> 8);
   POKE(VIDEO_MEM_2_LO, value);
   POKE(VIDEO_MEM_1_VAL, 4);
   while (PEEK(VIDEO_MEM_2_IDX) != 0 || PEEK(VIDEO_MEM_1_IDX) != 0) {}
   POKE(VIDEO_MEM_FLAGS, 0);
   POKE(VIDEO_MEM_1_IDX, 0);
   POKE(VIDEO_MEM_2_IDX, 0);
}

// Write an extra register through the overlay
static void set_extra_reg(unsigned char reg, unsigned char value) {
   POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
   POKE(VIDEO_MEM_1_IDX, 0);
   POKE(VIDEO_MEM_1_HI, 0);
   POKE(VIDEO_MEM_1_LO, reg);
   POKE(VIDEO_MEM_1_VAL, value);
   POKE(VIDEO_MEM_FLAGS, 0);
}

static unsigned char get_extra_reg(unsigned char reg) {
   unsigned char value;
   POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
   POKE(VIDEO_MEM_1_IDX, 0);
   POKE(VIDEO_MEM_1_HI, 0);
   POKE(VIDEO_MEM_1_LO, reg);
   value = PEEK(VIDEO_MEM_1_VAL);
   POKE(VIDEO_MEM_FLAGS, 0);
   return value;
}

// The 3 bit pixel value (0-7) for sprite n at x,y.
//
//   row 0      : solid 7
//   rows 1-8   : 8 vertical stripes 3 pixels wide, values 0-7 left to
//                right (the first stripe is transparent)
//   row 9      : transparent
//   row 10     : a bar of value 7, 3 * (n + 1) pixels long, so every
//                sprite has different data in all three planes
//   row 11     : transparent
//   rows 12-19 : the stripes again, values 7-0 left to right
//   row 20     : solid 7
static unsigned char pixel_value(unsigned char n,
                                 unsigned char x, unsigned char y) {
   if (y == 0 || y == 20)
      return 7;
   if (y == 9 || y == 11)
      return 0;
   if (y == 10)
      return (x < 3 * (n + 1)) ? 7 : 0;
   if (y < 9)
      return x / 3;
   return 7 - x / 3;
}

// Build all three planes for sprite n
static void make_sprite(unsigned char n) {
   unsigned char x, y, b, bit, v;
   unsigned char p0, p1, p2;
   unsigned char i = 0;

   for (y = 0; y < 21; y++) {
      for (b = 0; b < 3; b++) {
         p0 = 0; p1 = 0; p2 = 0;
         for (bit = 0; bit < 8; bit++) {
            x = b * 8 + bit;
            v = pixel_value(n, x, y);
            p0 = (p0 << 1) | (v & 1);
            p1 = (p1 << 1) | ((v >> 1) & 1);
            p2 = (p2 << 1) | ((v >> 2) & 1);
         }
         POKE(PLANE0_ADDR(n) + i, p0);  // legacy data in DRAM
         vpoke(PLANE1_ADDR(n) + i, p1); // 1st half of the block
         vpoke(PLANE2_ADDR(n) + i, p2); // 2nd half of the block
         i++;
      }
   }
   // Unused 64th byte of each slot
   POKE(PLANE0_ADDR(n) + 63, 0);
   vpoke(PLANE1_ADDR(n) + 63, 0);
   vpoke(PLANE2_ADDR(n) + 63, 0);
}

// Flat extended palette entry i (0-31) is color (i % 15) + 1 so black,
// the background used here, is never a sprite color.
//
//   extended_palette[p][e] = ((p * 4 + e) % 15) + 1
static void make_palettes(void) {
   unsigned char i, c0, c1;
   for (i = 0; i < 16; i++) {
      c0 = ((i * 2) % 15) + 1;      // low nibble, even entry
      c1 = ((i * 2 + 1) % 15) + 1;  // high nibble, odd entry
      set_extra_reg(EXT_PALETTE_START + i, c0 | (c1 << 4));
   }
}

static void sprites_on(void) {
   unsigned char n;
   unsigned int x;
   unsigned char msb = 0;

   for (n = 0; n < NUM_SPRITES; n++) {
      POKE(SPRITE_PTRS + n, FIRST_PTR + n);
      // Low 3 bits of the sprite color select the starting palette
      POKE(0xd027L + n, n);
      if (n < 4) {
         // Top row, normal size
         x = 48 + n * 64;
         POKE(0xd001L + n * 2, 114);
      } else {
         // Bottom row, expanded in x and y
         x = 48 + (n - 4) * 64;
         POKE(0xd001L + n * 2, 162);
      }
      POKE(0xd000L + n * 2, x & 0xff);
      if (x > 255)
         msb |= (1 << n);
   }
   POKE(0xd010L, msb);
   POKE(0xd01cL, 0);    // no multicolor sprites
   POKE(0xd01bL, 0);    // sprites in front
   POKE(0xd017L, 0xf0); // sprites 4-7 y expanded
   POKE(0xd01dL, 0xf0); // sprites 4-7 x expanded
   POKE(0xd015L, 0xff);
}

void main(void)
{
   unsigned short caps;
   unsigned char n;
   unsigned char base_lo, base_msb;
   unsigned char saved_mode1, saved_mode2;
   unsigned char saved_d020, saved_d021;

   if (!enable_kawari()) {
      printf ("kawari not detected\n");
      return;
   }

   POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
   caps = get_capability_bits();
   POKE(VIDEO_MEM_FLAGS, 0);
   if (!(caps & (CAP_ENH_SPRITES_BIT << 8))) {
      printf ("enhanced sprites not available\n");
      return;
   }

   saved_d020 = PEEK(0xd020L);
   saved_d021 = PEEK(0xd021L);
   saved_mode1 = PEEK(VIDEO_MODE1);
   saved_mode2 = PEEK(VIDEO_MODE2);

   POKE(0xd015L, 0);
   POKE(0xd020L, 11);
   POKE(0xd021L, 0);
   POKE(646, 1);
   CLRSCRN;
   printf ("enhanced sprites test\n\n");
   printf ("building sprite data...");

   for (n = 0; n < NUM_SPRITES; n++)
      make_sprite(n);
   make_palettes();

   // Plane bases. Low 8 bits per sprite, bit 8 of all sprites in one
   // register. Read back the last one of each.
   for (n = 0; n < NUM_SPRITES; n++)
      set_extra_reg(SPRITE_ENH_BASE + n, PLANE_BASE(n) & 0xff);
   set_extra_reg(SPRITE_ENH_BASE_MSB, 0xf0);
   base_lo = get_extra_reg(SPRITE_ENH_BASE + 7);
   base_msb = get_extra_reg(SPRITE_ENH_BASE_MSB);

   // Enable enhanced mode for all 8 sprites and read it back
   set_extra_reg(SPRITE_ENH, 0xff);
   n = get_extra_reg(SPRITE_ENH);

   CLRSCRN;
   printf ("enhanced sprites test\n");
   printf ("sprite_enh ($e0) = $%02x %s\n", n,
           n == 0xff ? "ok" : "fail, expected $ff");
   printf ("base7 ($ef) = $%02x %s\n", base_lo,
           base_lo == (BASE_4_7 & 0xff) ? "ok" : "fail, expected $12");
   printf ("base msb ($e1) = $%02x %s\n\n", base_msb,
           base_msb == 0xf0 ? "ok" : "fail, expected $f0");
   printf ("top: 0-3  bottom: 4-7 expanded\n");
   printf ("7 color stripes, bar length = sprite+1\n");
   printf ("press a key for 320x200x16 bitmap");

   sprites_on();
   WAITKEY;

   // Same sprites over a full 32k hires bitmap. Both 32k pages are
   // filled to their 32000th byte. The sprite planes live beyond that
   // (sprites 0-3 in the 1st page, 4-7 in the 2nd) so the sprites must
   // look the same as before.
   fill(0x0000, 32000, 0x6e);
   fill(0x8000, 32000, 0xb9);
   POKE(VIDEO_MODE2, 0); // show the 1st 32k page
   set_hires_mode(2);
   HIRES_ON();
   WAITKEY;

   POKE(VIDEO_MODE2, 1); // show the 2nd 32k page
   WAITKEY;

   // Restore
   POKE(0xd015L, 0);
   POKE(0xd017L, 0);
   POKE(0xd01dL, 0);
   POKE(0xd010L, 0);
   set_extra_reg(SPRITE_ENH, 0);
   HIRES_OFF();
   POKE(VIDEO_MODE1, saved_mode1);
   POKE(VIDEO_MODE2, saved_mode2);
   POKE(0xd020L, saved_d020);
   POKE(0xd021L, saved_d021);
   CLRSCRN;
   printf ("done\n");
}
