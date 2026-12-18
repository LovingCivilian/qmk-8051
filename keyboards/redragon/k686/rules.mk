include keyboards/redragon/common-sh68f90/redragon_sh68f90.mk

# BK3632 radio link and EUART interrupt handler
SRC += bk3632.c
MCS51_ISR_HEADERS += bk3632.h
