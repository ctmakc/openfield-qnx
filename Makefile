# Host build (Linux/macOS):      make
# QNX 8.0 build (after `source ~/qnx800/qnxsdp-env.sh`):
#   make qnx            -> build/x86_64/ofnode, build/x86_64/selftest   (QEMU x86_64 target)
#   make qnx ARCH=aarch64le                                              (Raspberry Pi 4/5, QEMU aarch64)
SRC = src/ofnode.c src/mavlink_min.c src/sha256.c src/journal.c
LIB = src/mavlink_min.c src/sha256.c src/journal.c
CFLAGS ?= -O2 -Wall -Wextra -std=c11
ARCH ?= x86_64

host: build/host/ofnode build/host/selftest

build/host/ofnode: $(SRC)
	mkdir -p build/host && $(CC) $(CFLAGS) -D_DEFAULT_SOURCE -o $@ $(SRC) -lpthread
build/host/selftest: tests/selftest.c $(LIB)
	mkdir -p build/host && $(CC) $(CFLAGS) -D_DEFAULT_SOURCE -o $@ tests/selftest.c $(LIB)

ifeq ($(ARCH),x86_64)
QCC_TARGET = gcc_ntox86_64
else
QCC_TARGET = gcc_ntoaarch64le
endif

qnx:
	mkdir -p build/$(ARCH)
	qcc -V$(QCC_TARGET) -O2 -Wall -std=gnu11 -o build/$(ARCH)/ofnode $(SRC) -lsocket
	qcc -V$(QCC_TARGET) -O2 -Wall -std=gnu11 -o build/$(ARCH)/selftest tests/selftest.c $(LIB)

test: host
	cd build/host && ./selftest

clean:
	rm -rf build
.PHONY: host qnx test clean
