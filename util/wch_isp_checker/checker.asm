; First-boot checker for wch_isp.py, for CH555 chips on which the WCH bootloader cannot read flash after a call from
; the firmware.
;
; wch_isp.py writes an image from its second page on, and a temporary first page: 00 00, then an LJMP to the checker.
; Then it resets the chip. The CPU starts at 0x0000 and runs through the two zero bytes (NOP) to the LJMP, which leads
; here. The checker computes the CRC-32 of 0x0040-0xEFFF. If it is correct, the checker writes the first page of the
; image from the copy at PAGE0, compares it, erases itself and resets the chip, which starts the firmware. The flash
; then holds the image and nothing else. In all other cases the first page is not complete and the checker calls the
; WCH bootloader, so the computer sees 4348:55e0 again. As long as the first two bytes are 00 00, the chip also starts
; the bootloader at every power-up.
;
; The chip ignores a program or erase command for the first page when code below the bootloader gives it, although
; ROM_STATUS shows no error (measured on a K552, VS11K28A N23JUL15). So the checker calls the routines of the bootloader
; (version 2.3.0), after it has compared some of their bytes.
;
; The checker cannot return to a page that it erased. So the page with the routine "remove" goes last, and the erase
; routine of the bootloader then returns to the code of the bootloader that resets the chip.
;
; Before the call of the bootloader, the checker leaves its result in xRAM: 0xCE at 0x10C6, the reason (R0) at 0x10C7
; and the CRC at 0x10D2-0x10D5. In a session after a call from the firmware the bootloader does not write these bytes
; of its READ_CONFIG reply, so wch_isp.py reads them there. When the first page is complete, the checker writes 0xCD to
; 0x10C6 instead: if the firmware then calls the bootloader itself, as QMK does while Esc is held, wch_isp.py must not
; take that for an error.
;
; Flash from 0xEE80: this code, then at PAGE0 the copy of the first page, then at 0xEFFC the CRC-32 of 0x0040-0xEFFB
; (little-endian). It runs from a reset: interrupts off, SP = 7, pins as inputs with pull-up.

        .module checker

P0      = 0x80
DPL     = 0x82
DPH     = 0x83
P1_MOD_OC   = 0x92
P1_DIR_PU   = 0x93
P1_5        = 0x95
P3_MOD_OC   = 0x96
P3_DIR_PU   = 0x97
SAFE_MOD    = 0xA1
IE          = 0xA8
P3      = 0xB0
GLOBAL_CFG  = 0xB1
P0_MOD_OC   = 0xC4
P0_DIR_PU   = 0xC5
BL_RESET    = 0xFCB1                    ; safe mode, GLOBAL_CFG = bSW_RESET, SJMP .
BL_PROGRAM  = 0xFD69                    ; R6:R7 address, R5 length, R2:R3 data in xRAM; R7 = 0: good
BL_ERASE    = 0xFF1B                    ; R6:R7 address in the page; changes only A and R7
BOOTLOADER  = 0xF400
CODE_WE     = 0x08

PAGE0   = 0xEFBC
END_HI  = 0xF0
XBUF_HI = 0x10                          ; xRAM 0x1000, 64-byte aligned

        .area CHECKER (ABS,CODE)
        .org 0xEE80

start:  ljmp    check

; --- the first page is complete: erase the pages of the checker from the last (0xEFC0) to the second (0xEEC0), then
; this one. This routine must be in the first page of the checker.
remove: mov     r1,#0xC0
        mov     r6,#0xEF
        mov     r2,#5
page:   mov     0x07,r1                 ; R7
        lcall   BL_ERASE
        mov     a,r1
        add     a,#0xC0                 ; 64 less; no carry: borrow from R6
        mov     r1,a
        jc      same
        dec     r6
same:   djnz    r2,page
        mov     dptr,#BL_RESET
        push    DPL
        push    DPH
        mov     0x07,r1
        ljmp    BL_ERASE                ; returns to BL_RESET

check:  mov     IE,#0

; --- CRC-32 (reflected, 0xEDB88320) of 0x0040-0xEFFF in R7:R4. With the CRC at the end, the result is 0xDEBB20E3.
        mov     a,#0xFF
        mov     r4,a
        mov     r5,a
        mov     r6,a
        mov     r7,a
        mov     dptr,#0x0040
crc:    clr     a
        movc    a,@a+dptr
        xrl     a,r4
        mov     r4,a
        mov     r3,#8
bit:    clr     c
        mov     a,r7
        rrc     a
        mov     r7,a
        mov     a,r6
        rrc     a
        mov     r6,a
        mov     a,r5
        rrc     a
        mov     r5,a
        mov     a,r4
        rrc     a
        mov     r4,a
        jnc     noxor
        xrl     0x07,#0xED              ; R7
        xrl     0x06,#0xB8
        xrl     0x05,#0x83
        xrl     0x04,#0x20
noxor:  djnz    r3,bit
        inc     dptr
        mov     a,DPH
        cjne    a,#END_HI,crc
        mov     dptr,#0x10D2
        mov     a,r4
        movx    @dptr,a
        inc     dptr
        mov     a,r5
        movx    @dptr,a
        inc     dptr
        mov     a,r6
        movx    @dptr,a
        inc     dptr
        mov     a,r7
        movx    @dptr,a
        mov     r0,#1                   ; reason 1: CRC
        cjne    r4,#0xE3,hop
        cjne    r5,#0x20,hop
        cjne    r6,#0xBB,hop
        cjne    r7,#0xDE,hop

; --- are the three routines of the bootloader where they should be?
        inc     r0                      ; reason 2: other bootloader
        mov     dptr,#BL_PROGRAM
        clr     a
        movc    a,@a+dptr
        cjne    a,#0x8F,hop
        mov     a,#4
        movc    a,@a+dptr
        cjne    a,#0xED,hop
        mov     dptr,#BL_ERASE
        clr     a
        movc    a,@a+dptr
        cjne    a,#0x8E,hop
        mov     a,#4
        movc    a,@a+dptr
        cjne    a,#0x75,hop
        mov     dptr,#BL_RESET
        clr     a
        movc    a,@a+dptr
        cjne    a,#0x75,hop
        mov     a,#8
        movc    a,@a+dptr
        cjne    a,#0x10,hop

; --- the first page: copy it to xRAM, erase the temporary one, program it, compare it
        mov     r0,#0
copy:   mov     a,r0
        mov     dptr,#PAGE0
        movc    a,@a+dptr
        mov     DPL,r0
        mov     DPH,#XBUF_HI
        movx    @dptr,a
        inc     r0
        cjne    r0,#64,copy

; Bytes 0 and 1 come last: as long as they are 00 00, a power-up starts the bootloader.
        mov     r1,#CODE_WE
        acall   cfg
        acall   erase0
        mov     r7,#2
        mov     r5,#62
        acall   prog
        mov     r7,#0
        mov     r5,#2
        acall   prog
        mov     dptr,#0x10C6            ; the result: the image is complete
        mov     a,#0xCD
        movx    @dptr,a
        ljmp    remove

hop:    sjmp    toboot                  ; the conditional jumps above do not reach further

; --- set the bits R1 of GLOBAL_CFG
cfg:    mov     SAFE_MOD,#0x55
        mov     SAFE_MOD,#0xAA
        mov     GLOBAL_CFG,r1
        mov     SAFE_MOD,#0
        ret

; --- erase the first page
erase0: clr     a
        mov     r6,a
        mov     r7,a
        ljmp    BL_ERASE

; --- program R5 bytes at R7 in the first page and compare them; does not return if they differ
prog:   mov     r6,#0
        mov     r2,#XBUF_HI
        mov     a,r7
        mov     r3,a
        push    0x07
        push    0x05
        lcall   BL_PROGRAM
        pop     0x05
        pop     0x00                    ; R0: address
cmp:    mov     a,r0
        mov     dptr,#PAGE0
        movc    a,@a+dptr
        mov     r3,a
        mov     a,r0
        mov     dptr,#0
        movc    a,@a+dptr
        xrl     a,r3
        jnz     undo
        inc     r0
        djnz    r5,cmp
        ret

undo:   acall   erase0
        mov     r1,#0
        acall   cfg
        mov     r0,#3                   ; reason 3: the first page did not read back as written

; --- the WCH bootloader, with P1.5 low. The LED columns on P0 and P3 are driven high, as in evision_wch_stone.
toboot: mov     dptr,#0x10C6
        mov     a,#0xCE
        movx    @dptr,a
        inc     dptr
        mov     a,r0
        movx    @dptr,a
        clr     a
        mov     P0_MOD_OC,a
        mov     P3_MOD_OC,a
        dec     a
        mov     P0,a
        mov     P3,a
        mov     P0_DIR_PU,a
        mov     P3_DIR_PU,a
        anl     P1_MOD_OC,#0xDF
        orl     P1_DIR_PU,#0x20
        clr     P1_5
        lcall   BOOTLOADER
        sjmp    .
