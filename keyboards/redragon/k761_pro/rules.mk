include keyboards/redragon/common-sh68f90/redragon_sh68f90.mk

# Wireless module and link driver for the other chip (includes the EUART ISR)
SRC += wireless.c link.c
MCS51_ISR_HEADERS += link.h
