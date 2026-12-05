        .export _progress, _progress_line
        .importzp ptr1, ptr2, ptr3

CHROUT      = $ffd2
LINE_START  = $d1
TEXT_COLOR  = $0286
SCREEN_PAGE = $0288
COLOR_PAGE  = $d8
WIDTH       = 40

        .bss
_progress_line: .res 2
color_line:     .res 2

        .code

; void __fastcall__ progress(char *text)
; The first call after progress_line is zeroed keeps the cursor's line
; for itself and moves the cursor below it; every call rewrites that line.
_progress:
        sta ptr1
        stx ptr1+1
        lda _progress_line+1
        bne draw

        lda #13
        jsr CHROUT
        sec
        lda LINE_START
        sbc #WIDTH
        sta _progress_line
        sta color_line
        lda LINE_START+1
        sbc #0
        sta _progress_line+1
        sec
        sbc SCREEN_PAGE
        clc
        adc #COLOR_PAGE
        sta color_line+1

draw:   lda _progress_line
        sta ptr2
        lda _progress_line+1
        sta ptr2+1
        lda color_line
        sta ptr3
        lda color_line+1
        sta ptr3+1
        ldx #0
        ldy #0
next:   lda #' '
        cpx #0
        bne put
        lda (ptr1),y
        bne code
        inx
        lda #' '
        bne put
code:   cmp #$40
        bcc put
        cmp #$c0
        bcc lower
        sbc #$40
lower:  sec
        sbc #$40
put:    sta (ptr2),y
        lda TEXT_COLOR
        sta (ptr3),y
        iny
        cpy #WIDTH
        bne next
        rts
