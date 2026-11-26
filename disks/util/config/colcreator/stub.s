; The program COLCREATOR saves to disk. This is everything except the
; register table, which menu.c appends: (register, value) byte pairs
; ending with a 0 byte.
;
; It is assembled to run at $0801 but is only ever data to COLCREATOR:
;
;   10 SYS2061
;
; The machine code turns on the Kawari extensions, makes sure there is
; a Kawari, writes the table to the extra registers and returns to BASIC.

        .export _stub, _stub_size

        .segment "RODATA"

_stub:
        .org $07FF

stub_start:
        .word $0801             ; load address
        .word basic_end         ; link to next line
        .word 10                ; line number
        .byte $9E, "2061", 0    ; SYS2061
basic_end:
        .word 0                 ; end of BASIC program

entry:
        .assert entry = 2061, error, "SYS address does not match entry"

        JSR KAWARI_INIT
        LDA #0                  ; any firmware version will do
        LDX #0
        JSR KAWARI_CHECK_VERSION
        BCC no_kawari

        LDA #$20                ; extra register overlay on
        STA KAWARI_FLAGS
        LDY #0
        STY KAWARI_HI
next:   LDA table,Y
        BEQ done
        STA KAWARI_LO
        INY
        LDA table,Y
        STA KAWARI_VAL
        INY
        BNE next
done:   LDA #0                  ; overlay off
        STA KAWARI_FLAGS
        RTS

no_kawari:
        LDY #0
msg:    LDA no_kawari_msg,Y
        BEQ msg_done
        JSR $FFD2               ; CHROUT
        INY
        BNE msg
msg_done:
        RTS

no_kawari_msg:
        .byte "kawari not detected", 13, 0

        .include "kawari-util.inc"

table:                          ; appended by COLCREATOR
stub_end:
        .reloc

_stub_size:
        .word stub_end - stub_start
