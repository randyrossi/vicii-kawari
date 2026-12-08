#include "tests.h"
#include "macros.h"

#include <6502.h>
#include <peekpoke.h>
#include <kawari.h>
#include <util.h>
#include <stdio.h>

// Auto inc/dec of the port address when the port is pointed at the block
// ram backed extra registers in the overlay (RGB palette 0x40-0x7f and
// composite luma/phase/amplitude 0xa0-0xcf).
//
// Regression test: a write to these registers used to leave the port on
// the first address (reads advanced, writes did not), so every write of an
// auto inc sequence landed on the same register.
//
// Nothing here sets the persist flag, and the registers are put back the
// way they were found, pass or fail. The picture may flicker meanwhile.

#define RGB_START 0x40
#define OVL_MAX 64

static unsigned char saved[OVL_MAX];

// Pattern written to register n of a range
#define PATTERN(n, mask) ((unsigned char)(((n) * 5 + 3) & (mask)))

// Read/write one overlay register at an explicit address, no auto inc/dec
static unsigned char ovl_get(unsigned char reg)
{
  POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
  POKE(VIDEO_MEM_1_HI, 0);
  POKE(VIDEO_MEM_1_LO, reg);
  return PEEK(VIDEO_MEM_1_VAL);
}

static void ovl_set(unsigned char reg, unsigned char val)
{
  POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
  POKE(VIDEO_MEM_1_HI, 0);
  POKE(VIDEO_MEM_1_LO, reg);
  POKE(VIDEO_MEM_1_VAL, val);
}

// The checks. Returns 0 on pass, otherwise the number of the check that
// failed. dec = 0 walks up from start, dec = 1 walks down from the end.
// skip3 leaves the value of every 4th register unchecked (the unused 4th
// byte of each RGB palette entry).
//
// One copy per port, with the port registers as constants. They must be
// constants: with a computed address cc65 stores through a pointer
// (sta (ptr),y), which reads the address once before writing it, and that
// extra read of the value register is itself a port access.
#define DEFINE_CHECK(NAME, LO, HI, VAL, SHIFT) \
static unsigned char NAME(unsigned char start, unsigned char count, \
                          unsigned char mask, \
                          unsigned char dec, unsigned char skip3) \
{ \
  unsigned char n; \
  unsigned char idx; \
  unsigned char v; \
  unsigned char first = dec ? start + count - 1 : start; \
  unsigned char last = dec ? start - 1 : start + count; \
  unsigned char flags = VMEM_FLAG_REGS_BIT | ((dec ? 2 : 1) << (SHIFT)); \
 \
  /* 1,2. Each write advances the port by one */ \
  POKE(VIDEO_MEM_FLAGS, flags); \
  POKE(HI, 0); \
  POKE(LO, first); \
  for (n = 0; n < count; n++) { \
     v = PATTERN(dec ? count - 1 - n : n, mask); \
     POKE(VAL, v); \
     if (PEEK(LO) != (unsigned char)(dec ? first - n - 1 : first + n + 1)) \
        return 1; \
  } \
  if (PEEK(LO) != last) return 2; \
 \
  /* 3. Every register got its own value, checked at explicit addresses */ \
  for (n = 0; n < count; n++) { \
     if (skip3 && (n & 3) == 3) continue; \
     if (ovl_get(start + n) != PATTERN(n, mask)) return 3; \
  } \
 \
  /* 4,5. Each read advances the port by one, returns the right register */ \
  POKE(VIDEO_MEM_FLAGS, flags); \
  POKE(HI, 0); \
  POKE(LO, first); \
  for (n = 0; n < count; n++) { \
     idx = dec ? count - 1 - n : n; \
     v = PEEK(VAL); \
     if (!(skip3 && (idx & 3) == 3) && v != PATTERN(idx, mask)) return 4; \
  } \
  if (PEEK(LO) != last) return 5; \
 \
  return 0; \
}

DEFINE_CHECK(check_1, VIDEO_MEM_1_LO, VIDEO_MEM_1_HI, VIDEO_MEM_1_VAL, 0)
DEFINE_CHECK(check_2, VIDEO_MEM_2_LO, VIDEO_MEM_2_HI, VIDEO_MEM_2_VAL, 2)

// Save the range, run the checks, put the range back. need_cap is the
// CAP_LO bit the board must have for the range to exist; without it the
// test passes without doing anything.
static int run(unsigned char start, unsigned char count, unsigned char mask,
               unsigned char port, unsigned char dec, unsigned char skip3,
               unsigned short need_cap)
{
  unsigned char n;
  unsigned char res;

  // get_capability_bits expects the overlay to be on already
  POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
  POKE(VIDEO_MEM_1_HI, 0);
  if (!(get_capability_bits() & need_cap)) {
     POKE(VIDEO_MEM_FLAGS, 0);
     printf ("(n/a)");
     return 0;
  }

  for (n = 0; n < count; n++)
     saved[n] = ovl_get(start + n);

  res = port == 2 ? check_2(start, count, mask, dec, skip3)
                  : check_1(start, count, mask, dec, skip3);

  for (n = 0; n < count; n++)
     ovl_set(start + n, saved[n]);
  POKE(VIDEO_MEM_FLAGS, 0);

  if (res) {
     printf ("check %d", res);
     return 1;
  }
  return 0;
}

int auto_inc_ovl_luma(void)
{
  return run(LUMA_START, 16, 0x3f, 1, 0, 0, CAP_CONFIG_LUMA_BIT);
}

int auto_inc_ovl_phase(void)
{
  return run(PHASE_START, 16, 0xff, 1, 0, 0, CAP_CONFIG_LUMA_BIT);
}

int auto_inc_ovl_ampl(void)
{
  return run(AMPLITUDE_START, 16, 0x0f, 1, 0, 0, CAP_CONFIG_LUMA_BIT);
}

int auto_dec_ovl_luma(void)
{
  return run(LUMA_START, 16, 0x3f, 1, 1, 0, CAP_CONFIG_LUMA_BIT);
}

int auto_inc_ovl_luma_b(void)
{
  return run(LUMA_START, 16, 0x3f, 2, 0, 0, CAP_CONFIG_LUMA_BIT);
}

int auto_inc_ovl_rgb(void)
{
  return run(RGB_START, 64, 0x3f, 1, 0, 1, CAP_CONFIG_RGB_BIT);
}
