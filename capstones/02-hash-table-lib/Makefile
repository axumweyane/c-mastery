# Capstone 02 — libkht

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g -Iinclude
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude

BUILD = build
SRCS  = src/kht_str.c src/kht_int64.c
OBJS  = $(BUILD)/kht_str.o $(BUILD)/kht_int64.o
PIC   = $(BUILD)/kht_str.pic.o $(BUILD)/kht_int64.pic.o

LIB_NAME = kht
SO_MAJOR = 1
SO_FULL  = $(BUILD)/lib$(LIB_NAME).so.$(SO_MAJOR).0.0
SO_NAME  = lib$(LIB_NAME).so.$(SO_MAJOR)

.PHONY: all debug clean test bench valgrind

all: dirs $(BUILD)/lib$(LIB_NAME).a $(SO_FULL) $(BUILD)/lib$(LIB_NAME).so

dirs:
	@mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c include/kht.h
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.pic.o: src/%.c include/kht.h
	$(CC) $(CFLAGS) -fPIC -c $< -o $@

$(BUILD)/lib$(LIB_NAME).a: $(OBJS)
	$(AR) rcs $@ $(OBJS)

$(SO_FULL): $(PIC)
	$(CC) -shared -Wl,-soname,$(SO_NAME) -o $@ $(PIC)
	ln -sf $(notdir $(SO_FULL)) $(BUILD)/$(SO_NAME)

$(BUILD)/lib$(LIB_NAME).so: $(SO_FULL)
	ln -sf $(SO_NAME) $(BUILD)/lib$(LIB_NAME).so

# --- tests ---
$(BUILD)/test_kht: tests/test_kht.c $(BUILD)/lib$(LIB_NAME).a
	$(CC) $(CFLAGS) tests/test_kht.c $(BUILD)/lib$(LIB_NAME).a -o $@

test: $(BUILD)/test_kht
	$(BUILD)/test_kht

# --- bench ---
$(BUILD)/bench: bench/bench.c $(BUILD)/lib$(LIB_NAME).a
	$(CC) $(CFLAGS) bench/bench.c $(BUILD)/lib$(LIB_NAME).a -o $@

bench: $(BUILD)/bench
	$(BUILD)/bench

# --- sanitizer build ---
debug: $(BUILD)/test_kht.dbg

$(BUILD)/test_kht.dbg: tests/test_kht.c src/kht_str.c src/kht_int64.c include/kht.h
	$(CC) $(DBGFLAGS) tests/test_kht.c src/kht_str.c src/kht_int64.c -o $@

valgrind: $(BUILD)/test_kht
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all $(BUILD)/test_kht

clean:
	rm -rf $(BUILD)
	rm -f core core.* vgcore.*
