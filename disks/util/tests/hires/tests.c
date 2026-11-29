#include <6502.h>
#include <peekpoke.h>

#include "kawari.h"

#include "tests.h"

void fill(unsigned int addr,
          unsigned int size,
          unsigned int value ) {
  POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_DMA);
  POKE(VIDEO_MEM_1_LO, addr & 0xff);
  POKE(VIDEO_MEM_1_HI, addr >> 8);
  POKE(VIDEO_MEM_1_IDX, size & 0xff);
  POKE(VIDEO_MEM_2_IDX, size >> 8);
  POKE(VIDEO_MEM_2_LO, value); // fill byte
  POKE(VIDEO_MEM_1_VAL, 4); // do fill
  // Wait
  while (PEEK(VIDEO_MEM_2_IDX) != 0) {}
}

// Point video mem port 1 at addr with auto increment so that
// successive writes to VIDEO_MEM_1_VAL fill consecutive bytes.
void vseek(unsigned int addr) {
  POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_AUTO_INC_1);
  POKE(VIDEO_MEM_1_IDX, 0);
  POKE(VIDEO_MEM_1_LO, addr & 0xff);
  POKE(VIDEO_MEM_1_HI, addr >> 8);
}

// Wait for a key. Returns 1 if it was space, 0 for any other key.
unsigned char wait_space(void) {
  static struct regs r;
  do { r.pc=0xF13E; _sys(&r); } while (r.a == 0);
  return r.a == ' ';
}
