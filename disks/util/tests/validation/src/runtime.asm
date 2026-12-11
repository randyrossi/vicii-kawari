; Native 6510 test harness. Generated test bodies are included by build.py.
; Result buffer $c000-$cfff; mailbox $02f0; scratch $e0-$ff.
.org $0801
.word $080b
.word 10
.byte $9e
.text "2064"
.byte 0
.word 0
.org $0810
entry:
    sei
    cld
    ldx #$ff
    txs
    lda #$35
    sta $01
    lda #$7f
    sta $dc0d
    sta $dd0d
    lda $dc0d
    lda $dd0d
    lda #0
    sta $d01a
    sta $d015
    sta $d011
    sta $02f0
    sta $e8
    sta $e9
    lda #<nmi
    sta $fffa
    lda #>nmi
    sta $fffb
    lda #<irq
    sta $fffe
    lda #>irq
    sta $ffff
    lda #0
    tax
clear_results:
    sta $c000,x
    sta $c100,x
    sta $c200,x
    sta $c300,x
    sta $c400,x
    sta $c500,x
    sta $c600,x
    sta $c700,x
    inx
    bne clear_results
    lda #$4b
    sta $c000
    lda #$57
    sta $c001
    lda #$54
    sta $c002
    lda #1
    sta $c003
    lda #$20
    sta $f7
    lda #$c0
    sta $f8
    jsr unlock
    lda #$83
    jsr overlay_read
    sta $c008
    lda #$84
    jsr overlay_read
    sta $c009
    lda #$87
    jsr overlay_read
    sta $c010
    sta $c00a
    ; The first 1.20 build (flashed before 10 Dec 2026) returns CAP_LO bit
    ; reversed and never sets the configurable-luma bit. Bit 5 is unused
    ; (always 0) in the correct order but is "composite" when reversed, so a
    ; set bit 5 means the early order: reverse it back and set config luma,
    ; which every official 1.20 build has. $C010 keeps the raw byte and
    ; $C011 is 1 when it was corrected.
    and #$20
    beq cap_order_ok
    ldy #8
    lda $c010
cap_reverse:
    lsr
    rol $c00a
    dey
    bne cap_reverse
    lda $c00a
    ora #$10
    sta $c00a
    lda #1
    sta $c011
cap_order_ok:
    lda #$88
    jsr overlay_read
    sta $c00b
    lda #$1f
    jsr overlay_read
    sta $c00c
    lda $d034
    sta $c00d
    ; An unsupported device cannot safely run any extension test.
    lda $c008
    cmp #1
    beq detected
    lda #2
    sta $c004
    jmp summary
detected:
    ldx #0
save_palette:
    txa
    clc
    adc #$40
    jsr overlay_read
    sta $ce00,x
    inx
    cpx #64
    bne save_palette
    ldx #0
save_extended:
    txa
    clc
    adc #$d0
    jsr overlay_read
    sta $ce40,x
    inx
    cpx #16
    bne save_extended
    ; Composite luma/phase/amplitude $A0-$CF, only where configurable.
    lda $c00a
    and #$10
    beq no_save_yuv
    ldx #0
save_yuv:
    txa
    clc
    adc #$a0
    jsr overlay_read
    sta $ce50,x
    inx
    cpx #48
    bne save_yuv
no_save_yuv:
    ; Stop the optional CPU before writing the complete VRAM address space.
    lda $c00b
    and #1
    beq no_cpu_start
    lda #$22
    ldx #1
    jsr overlay_write
no_cpu_start:
    jmp tests

; The first Kawari 1.20 build leaves its "VIC2" counter at 3 after an unlock, so a
; second unlock (after $80 deactivates) fails. Any other byte written to
; $D03F first clears the counter, so this unlock works on every firmware.
unlock:
    lda #0
    sta $d03f
; The plain sequence, used only by the activation case to detect the bug.
unlock_plain:
    lda #$56
    sta $d03f
    lda #$49
    sta $d03f
    lda #$43
    sta $d03f
    lda #$32
    sta $d03f
    rts
overlay_read:
    sta $d039
    lda #0
    sta $d035
    sta $d03a
    lda #$20
    sta $d03f
    lda $d03b
    rts
; Write back the start-up RGB, enhanced-multicolor and composite palettes.
restore_palettes:
    ldy #0
restore_palette:
    tya
    clc
    adc #$40
    ldx $ce00,y
    jsr overlay_write
    iny
    cpy #64
    bne restore_palette
    ldy #0
restore_extended:
    tya
    clc
    adc #$d0
    ldx $ce40,y
    jsr overlay_write
    iny
    cpy #16
    bne restore_extended
; Write back the start-up luma/phase/amplitude values (CAP_LO bit 4 only).
restore_yuv:
    lda $c00a
    and #$10
    beq restore_yuv_done
    ldy #0
restore_yuv_loop:
    tya
    clc
    adc #$a0
    ldx $ce50,y
    jsr overlay_write
    iny
    cpy #48
    bne restore_yuv_loop
restore_yuv_done:
    rts
overlay_write:
    sta $d039
    lda #0
    sta $d035
    sta $d03a
    lda #$20
    sta $d03f
    stx $d03b
    rts

; A = ID. Eight bytes per case: ID,status,expected,actual,address LE,index LE.
begin_case:
    sta $c00e
    ldy #0
    sta ($f7),y
    lda #1
    sta $f0
    lda #0
    sta $f4
    sta $f5
    rts
; A = actual, $f1 = expected; $f2/3 = diagnostic address, $f4/5 = index.
expect:
    cmp $f1
    beq expect_done
    pha
    lda $f0
    cmp #1
    bne expect_already
    lda #2
    sta $f0
    tya
    pha
    ldy #2
    lda $f1
    sta ($f7),y
    iny
    pla
    sta $ef
    pla
    sta ($f7),y
    iny
    lda $f2
    sta ($f7),y
    iny
    lda $f3
    sta ($f7),y
    iny
    lda $f4
    sta ($f7),y
    iny
    lda $f5
    sta ($f7),y
    ldy $ef
    rts
expect_already:
    pla
expect_done:
    rts
end_case:
    ldy #1
    lda $f0
    sta ($f7),y
    cmp #1
    bne end_not_pass
    inc $c005
    jmp end_count
end_not_pass:
    cmp #3
    bne end_failed
    inc $c007
    jmp end_count
end_failed:
    inc $c006
end_count:
    inc $c00f
    clc
    lda $f7
    adc #8
    sta $f7
    bcc end_done
    inc $f8
end_done:
    rts
wait_dma:
    ldx #0
    ldy #0
wait_dma_loop:
    lda $d035
    ora $d036
    beq wait_done
    dex
    bne wait_dma_loop
    dey
    bne wait_dma_loop
    jmp timed_out
wait_blit:
    ldx #0
    ldy #0
wait_blit_loop:
    lda $d03d
    beq wait_done
    dex
    bne wait_blit_loop
    dey
    bne wait_blit_loop
    jmp timed_out
wait_done:
    rts
timed_out:
    lda #4
    sta $f0
    jsr end_case
    lda #3
    sta $c004
    ; Do not submit another command to an engine that failed to finish.
    jmp summary

frame_wait:
    ldx #$ff
    ldy #$ff
frame_high:
    lda $d011
    bmi frame_low_init
    dex
    bne frame_high
    dey
    bne frame_high
    jmp timed_out
frame_low_init:
    ldx #$ff
    ldy #$ff
frame_low:
    lda $d011
    bpl wait_done
    dex
    bne frame_low
    dey
    bne frame_low
    jmp timed_out

irq:
    pha
    lda $d019
    sta $e9
    inc $e8
    sta $d019
    pla
    rti
nmi:
    rti

summary:
    sei
    lda $c004
    cmp #2
    beq summary_no_restore
    cmp #3
    beq summary_no_restore
    jsr restore_palettes
    ; Screens 10-11 leave enhanced sprites on; switch them off again.
    lda $c00b
    and #2
    beq summary_no_restore
    lda #$e0
    ldx #0
    jsr overlay_write
summary_no_restore:
    lda #0
    sta $d01a
    sta $d015
    sta $d037
    sta $d038
    sta $d03f
    sta $d020
    sta $d021
    sta $02f0
    lda #$1b
    sta $d011
    lda #8
    sta $d016
    lda #$14
    sta $d018
    lda $dd02
    ora #3
    sta $dd02
    lda $dd00
    ora #3
    sta $dd00
    ldx #0
summary_copy:
    lda summary_screen,x
    sta $0400,x
    lda summary_screen+256,x
    sta $0500,x
    lda summary_screen+512,x
    sta $0600,x
    lda summary_screen+744,x
    sta $06e8,x
    lda #1
    sta $d800,x
    sta $d900,x
    sta $da00,x
    sta $dae8,x
    inx
    bne summary_copy
    lda $c005
    ldx #<($0400+5*40+12)
    ldy #>($0400+5*40+12)
    jsr screen_hex
    lda $c006
    ldx #<($0400+6*40+12)
    ldy #>($0400+6*40+12)
    jsr screen_hex
    lda $c007
    ldx #<($0400+7*40+12)
    ldy #>($0400+7*40+12)
    jsr screen_hex
    lda $c004
    ldx #<($0400+8*40+12)
    ldy #>($0400+8*40+12)
    jsr screen_hex
    lda $c008
    ldx #<($0400+10*40+12)
    ldy #>($0400+10*40+12)
    jsr screen_hex
    lda $c009
    ldx #<($0400+10*40+15)
    ldy #>($0400+10*40+15)
    jsr screen_hex
    lda $c00a
    ldx #<($0400+11*40+12)
    ldy #>($0400+11*40+12)
    jsr screen_hex
    lda $c00b
    ldx #<($0400+11*40+15)
    ldy #>($0400+11*40+15)
    jsr screen_hex
    ; Early 1.20 CAP order: show "OLD" and the raw CAP_LO byte.
    lda $c011
    beq summary_cap_done
    lda #$0f
    sta $0400+11*40+19
    lda #$0c
    sta $0400+11*40+20
    lda #$04
    sta $0400+11*40+21
    lda $c010
    ldx #<($0400+11*40+23)
    ldy #>($0400+11*40+23)
    jsr screen_hex
summary_cap_done:
    ; Put the first failure ID in the summary for a hardware report.
    ldx #0
summary_find_fail:
    cpx $c00f
    beq summary_no_fail
    txa
    asl a
    asl a
    asl a
    clc
    adc #$20
    sta $ed
    lda #$c0
    adc #0
    sta $ee
    ; Use full 16-bit multiplication for IDs above 28.
    txa
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    clc
    adc #$c0
    sta $ee
    lda $ed
    cmp #$20
    bcs summary_no_carry
    inc $ee
summary_no_carry:
    ldy #1
    lda ($ed),y
    cmp #2
    beq summary_found
    cmp #4
    beq summary_found
    inx
    jmp summary_find_fail
summary_found:
    dey
    lda ($ed),y
    ldx #<($0400+13*40+12)
    ldy #>($0400+13*40+12)
    jsr screen_hex
summary_no_fail:
    lda $c006
    beq summary_green
    lda #2
    bne summary_border
summary_green:
    lda $c004
    cmp #1
    beq summary_pass
    lda #7
    bne summary_border
summary_pass:
    lda #5
summary_border:
    sta $d020
    lda $c004
    cmp #3
    beq suite_done
    jsr frame_wait
    jsr frame_wait
suite_done:
    nop
    lda #0
    sta $e0
menu_loop:
    lda $02f0
    beq menu_keyboard
    sta $e0
    lda #0
    sta $02f0
    jmp dispatch_visual
menu_keyboard:
    ; Raw CIA keyboard scan: SPACE = column 7, row 4.
    lda #$ff
    sta $dc02
    lda #0
    sta $dc03
    lda #$7f
    sta $dc00
    lda $dc01
    and #$10
    bne menu_loop
space_release:
    lda $dc01
    and #$10
    beq space_release
    inc $e0
    lda $e0
    cmp #12
    bcc dispatch_visual
    jmp summary
dispatch_visual:
    lda $c004
    cmp #1
    beq visual_allowed
    jmp menu_loop
visual_allowed:
    ; Screens 1-8 need hires (CAP_LO bit 7). Without it, go straight to
    ; screen 9, which uses only standard VIC-II text mode.
    lda $c00a
    bmi visual_go
    lda $e0
    cmp #9
    bcs visual_go
    lda #9
    sta $e0
visual_go:
    jmp visual_dispatch
screen_hex:
    stx $eb
    sty $ec
    pha
    lsr a
    lsr a
    lsr a
    lsr a
    tax
    lda hex_digits,x
    ldy #0
    sta ($eb),y
    pla
    and #15
    tax
    lda hex_digits,x
    iny
    sta ($eb),y
    rts
hex_digits:
.byte 48,49,50,51,52,53,54,55,56,57,1,2,3,4,5,6
