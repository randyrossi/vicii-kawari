# caps

Prints the true/false state of each capability bit reported by the
EXT_REG_CAP_LO (0x87) and EXT_REG_CAP_HI (0x88) extra registers, along
with the raw value of both registers. No expected values are checked.

    make
    LOAD"CAPS.PRG",8
    RUN
