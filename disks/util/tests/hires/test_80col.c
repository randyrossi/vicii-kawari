// Mode 000 (80 column text) 
//
// Rows 0-15 use every value 0-15 in the upper nibble of the color
// cell (one per row) and every foreground color across the columns.
// The upper nibble is also the attribute bits (blink,
// underline, reverse, alt char set). 

#include "tests.h"
#include "macros.h"

#include <string.h>
#include <6502.h>
#include <peekpoke.h>
#include <kawari.h>
#include <util.h>
#include <hires.h>

#define TXT_CHARS  0x0000  // 4k char definitions (CHAR_PIXEL_BASE 0)
#define TXT_MATRIX 0x1000  // 2k matrix (MATRIX_BASE 2)
#define TXT_COLOR  0x1800  // 2k color (COLOR_BASE 3)

#define LABEL_ROW 24

static struct regs r;

static unsigned char buf[256];

// Copy the 4k character ROM into video memory. The ROM shares its
// address range with the Kawari registers so go by way of a buffer.
static void copy_chars(void) {
   unsigned char n;
   unsigned char port;
   unsigned int i;

   for (n = 0; n < 16; n++) {
      SEI();
      port = PEEK(1);
      POKE(1, port & ~4);
      memcpy(buf, (void*)(0xd000 + n * 256), 256);
      POKE(1, port);
      CLI();

      vseek(TXT_CHARS + n * 256);
      for (i = 0; i < 256; i++)
         POKE(VIDEO_MEM_1_VAL, buf[i]);
   }
}

// Show a string of digits, spaces and letters on the label row.
static void label(const char* str) {
   unsigned char c;

   vseek(TXT_MATRIX + LABEL_ROW * 80);
   while ((c = *str++) != 0)
      POKE(VIDEO_MEM_1_VAL, c & 0x3f); // petscii to screen code
}

int test_80col(void) {
   unsigned char row;
   unsigned char col;
   unsigned char saved_d021;

   saved_d021 = PEEK(0xd021L);

   set_hires_mode(0); // 80 column text
   POKE(VIDEO_MODE1, PEEK(VIDEO_MODE1) & ~7); // CHAR_PIXEL_BASE 0
   POKE(VIDEO_MODE2, (TXT_MATRIX >> 11) | ((TXT_COLOR >> 11) << 4));
   POKE(0xd021L, 6);

   copy_chars();
   fill(TXT_MATRIX, 80 * 25, 32); // spaces
   // White, upper nibble 0 : d021 in mode 000, color 0 in mode 101
   fill(TXT_COLOR, 80 * 25, 1);

   vseek(TXT_MATRIX);
   for (row = 0; row < 16; row++)
      for (col = 0; col < 80; col++)
         POKE(VIDEO_MEM_1_VAL, 1 + (row + col) % 26); // a-z

   vseek(TXT_COLOR);
   for (row = 0; row < 16; row++)
      for (col = 0; col < 80; col++)
         POKE(VIDEO_MEM_1_VAL, (col / 5) | (row << 4));

   WAITKEY;

   POKE(0xd021L, saved_d021);
   return 0;
}
