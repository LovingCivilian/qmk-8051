include keyboards/redragon/common-sh68f90/redragon_sh68f90.mk

# Wireless module and BK3632 radio link (includes the EUART interrupt handler)
SRC += wireless.c bk3632.c
MCS51_ISR_HEADERS += bk3632.h
