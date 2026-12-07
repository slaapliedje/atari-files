# Files for the Atari ST. Cross-compiles with m68k-atari-mint gcc
# (https://tho-otto.m68k.eu/crossmint.php), installed anywhere; set CROSS to its prefix.
CROSS  ?= $(HOME)/opt/cross-mint/bin/m68k-atari-mint-
CC      = $(CROSS)gcc
STRIP   = $(CROSS)strip
CFLAGS  = -m68000 -Os -fomit-frame-pointer -Wall -Wno-pointer-sign -Isrc
LIBS    = -lgem

SRC = $(wildcard src/*.c)

all: build/FILES.PRG

build/FILES.PRG: $(SRC) src/files.h | build
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LIBS)
	$(STRIP) $@
	@ls -l $@ | awk '{print "FILES.PRG: " $$5 " bytes"}'

# Same program plus a script runner and NatFeats output for Hatari.
test: build/FILESTST.PRG build/STUB.PRG
build/FILESTST.PRG: $(SRC) src/files.h | build
	$(CC) $(CFLAGS) -DFILES_TEST -o $@ $(SRC) $(LIBS)

# A stand-in viewer the tests launch (it reports its arguments).
build/STUB.PRG: tests/tools/stub.c | build
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

build:
	mkdir -p build

clean:
	rm -rf build

# Release archive: FILES.PRG plus README and CHANGES as Atari text files (CR LF, 8.3 names).
VER = $(shell sed -n 's/^\#define VERSION "\(.*\)"/\1/p' src/files.h)
dist: build/FILES.PRG
	rm -rf build/dist && mkdir -p build/dist/FILES
	cp build/FILES.PRG build/dist/FILES/
	sed 's/$$/\r/' README.md > build/dist/FILES/README.TXT
	sed 's/$$/\r/' CHANGES.md > build/dist/FILES/CHANGES.TXT
	sed 's/$$/\r/' LICENSE > build/dist/FILES/LICENSE.TXT
	cd build/dist && zip -qrX ../FILES-$(VER).ZIP FILES
	@ls -l build/FILES-$(VER).ZIP | awk '{print $$NF ": " $$5 " bytes"}'

.PHONY: all test clean dist
