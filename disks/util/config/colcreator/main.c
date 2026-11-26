#include <stdio.h>
#include <6502.h>
#include <peekpoke.h>

#include "util.h"
#include "menu.h"

// Unlike the other config tools, this one never persists anything,
// so there is no need for the EEPROM to have been initialized.
void main()
{
    if (enable_kawari()) {
       HIRES_OFF();
       INIT_COLORS();
       main_menu();
    } else {
       printf ("kawari not detected");
    }
}
