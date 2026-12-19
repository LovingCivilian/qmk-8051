include keyboards/redragon/common-sh68f90/redragon_sh68f90.mk

# Link driver for the other chip (includes the EUART ISR)
SRC += link.c
MCS51_ISR_HEADERS += link.h
