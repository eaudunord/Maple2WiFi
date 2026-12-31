# Run from a KallistiOS shell. Override SERVER with your test PC's LAN address.
SERVER ?= 192.168.0.21
TARGETS = probe udp http
all: build/libmaple2wifi.a $(addsuffix .bin,$(TARGETS))
include $(KOS_BASE)/Makefile.rules

build:
	mkdir -p build

build/driver.o: kos/m2w_kos.c include/*.h | build
	kos-cc -std=gnu11 -Wall -Wextra -Iinclude -c $< -o $@

build/libmaple2wifi.a: build/driver.o
	$(KOS_AR) rcs $@ $<

# Recompile the small example when SERVER changes.
.SECONDARY:
.PHONY: FORCE all clean
build/%.elf: examples/%.c examples/common.h build/libmaple2wifi.a FORCE
	kos-cc -std=gnu11 -Wall -Wextra -Iinclude -DM2W_PC=$(SERVER) $< build/libmaple2wifi.a -o $@

%.bin: build/%.elf
	$(KOS_OBJCOPY) -O binary $< $@

clean:
	rm -f build/fixture.elf build/fixture.bin build/libmaple2wifi.a build/driver.o build/probe.elf build/udp.elf build/http.elf probe.bin udp.bin http.bin

# Repository-only offline test. No simulated peer is linked into the examples.
.PHONY: fixture
fixture: build/libmaple2wifi.a
	kos-cc -std=gnu11 -Iinclude -I../firmware -DM2W_PC=10.77.0.1 -Wl,--wrap=maple_queue_frame examples/udp.c ../tests/test_kos_peer.c $< -o build/fixture.elf
	$(KOS_OBJCOPY) -O binary build/fixture.elf build/fixture.bin
