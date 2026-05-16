# Capstone 05 — vrtk

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

# Victims compile WITHOUT stack protection / FORTIFY / PIE so the bugs
# are observable. (Production code obviously keeps all of those.)
# -Wno-stringop-overflow silences the "we know about that buffer overflow"
# warning that's the entire point of the file.
VICTIM_FLAGS = -std=c11 -O0 -g -fno-stack-protector -no-pie \
               -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
               -Wno-stringop-overflow -Wno-unused-result

TOOLS  = fuzzer tracer classify
VICTIMS = victim_easy victim_medium

.PHONY: all clean

all: $(TOOLS) $(VICTIMS)

fuzzer:   src/fuzzer.c
	$(CC) $(CFLAGS) $< -o $@
tracer:   src/tracer.c
	$(CC) $(CFLAGS) $< -o $@
classify: src/classify.c
	$(CC) $(CFLAGS) $< -o $@

victim_easy:   victims/victim_easy.c
	$(CC) $(VICTIM_FLAGS) $< -o $@
victim_medium: victims/victim_medium.c
	$(CC) $(VICTIM_FLAGS) $< -o $@

clean:
	rm -f $(TOOLS) $(VICTIMS) core core.* vgcore.*
	rm -rf crashes
