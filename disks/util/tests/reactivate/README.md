# reactivate

Checks that the extra registers can be re-activated after they have
been deactivated (bit 7 written to $D03F). See PR #49: a successful
"VIC2" unlock used to leave the activation counter in a state where
the next "VIC2" was ignored, so the next program printed "kawari not
detected" until the sequence was written twice. The "2 only" case
checks that the counter is cleared on unlock, so a lone "2" cannot
unlock again after a deactivate.

Each case unlocks, deactivates with a single write of $80, writes a
byte sequence to $D03F and then checks whether the registers are
locked ($D03F reads $FF) or unlocked. It covers one "VIC2" after a
deactivate, "VIC2" after an aborted partial sequence, sequences that
must stay locked, repeated deactivate/activate cycles and
enable_kawari() from the util library. Prints ok/fail per case and
"all passed" or a failure count.

Runs on real hardware and on Kawari-VICE. Kawari-VICE builds from
before bit 7 of $D03F was made to deactivate (it used to be an
emulator escape) stop with "deactivate had no effect". On hardware
the extensions lock jumper must be closed.

    make
    LOAD"REACTIVATE.PRG",8
    RUN
