include keyboards/redragon/common-ch555/redragon_ch555.mk

# 32 MHz Fsys, matching stock firmware V0101. Each LED frame (and thus the key sampling period) is 270336 clocks, or
# 8.4 ms at 32 MHz.
F_CPU = 32000000

# No EEPROM; QMK settings (eeconfig) live in RAM and are lost on power cycle.
EEPROM_DRIVER = transient

# Disabled to save flash space. Remove this line if you need send_string() (used by macros and QK_MAKE).
SEND_STRING_ENABLE = no
