; Loads a file through the mailbox at $7800: posts the file's
; name and waits for a host to write the file's bytes at its load
; address. Any host that can read and write C64 memory can serve
; it. menu.c and hosts use the same layout.
;
; A = name length, X/Y = name pointer (lo/hi)
; Returns X = 0 when the file is in place, else the host's status.

r0L         = $fb
r0H         = $fc
r1L         = $fd

MB          = $7800
MB_STATE    = MB + 5
MB_SEQ      = MB + 6
MB_NAME     = MB + 16
MB_STATUS   = MB + 33
MB_REPLY    = MB + 34
NAME_SIZE   = 16

STATE_WANT_FILE = 2
STATE_BUSY      = 3

_mailbox_load:
        stx r0L
        sty r0H
        cmp #NAME_SIZE
        bcc length_ok
        lda #NAME_SIZE - 1
length_ok:
        sta r1L

        ldy #0
copy:   cpy r1L
        beq pad
        lda (r0L),y
        sta MB_NAME,y
        iny
        bne copy
pad:    lda #0
pad_loop:
        sta MB_NAME,y
        iny
        cpy #NAME_SIZE
        bne pad_loop

        ; The sequence number moves before the state does, so a
        ; host that reads WANT_FILE never pairs it with the old one.
        inc MB_SEQ
        lda #STATE_WANT_FILE
        sta MB_STATE

wait:   lda MB_REPLY
        cmp MB_SEQ
        bne wait

        lda #STATE_BUSY
        sta MB_STATE
        ldx MB_STATUS
        rts

.export _mailbox_load
