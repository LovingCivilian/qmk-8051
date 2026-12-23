# Builds wch_isp_checker.bin in the directory above: the checker that wch_isp.py writes next to an image when the WCH
# bootloader cannot read flash. Needs the SDCC tools sdas8051 and sdld on PATH, and Python 3.
OUT = ../wch_isp_checker.bin

all: $(OUT)

# The code starts at 0xEE80 and must end below the copy of the first page at 0xEFBC.
$(OUT): .build/checker.ihx ihx2bin.py
	python3 -I ihx2bin.py $< $@ 0xEE80 0xEFBC

.build/checker.ihx: checker.asm
	mkdir -p .build
	cp checker.asm .build/
	cd .build && sdas8051 -plosgff checker.asm && sdld -i checker

clean:
	$(RM) -r .build

.PHONY: all clean
.DELETE_ON_ERROR:
