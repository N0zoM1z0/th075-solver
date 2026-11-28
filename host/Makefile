# 32-bit Linux build of the TH075 native host and environment worker.
CC ?= gcc
CFLAGS ?= -O2 -g -Wall -Wno-misleading-indentation
# -m32: the PE image runs natively; -mstackrealign: game code calls the stubs
# with 4-byte stack alignment; no PIE so 0x400000 stays free for the image.
ARCHFLAGS = -m32 -mstackrealign -fno-pie -no-pie -D_FILE_OFFSET_BITS=64 -fno-omit-frame-pointer
BUILD ?= ../build/host

all: $(BUILD)/th075env

$(BUILD)/th075env: runtime.c env.c policy.c runtime.h game.h protocol.h policy.h | $(BUILD)
	$(CC) $(CFLAGS) $(ARCHFLAGS) -msse2 -mfpmath=sse -o $@ runtime.c env.c policy.c -lm

$(BUILD):
	mkdir -p $@

clean:
	rm -f $(BUILD)/th075env

.PHONY: all clean
