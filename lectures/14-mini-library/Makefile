# Lecture 14 — libnumtools (static + shared) Makefile

CC       ?= gcc
STD       = -std=c11
WARN      = -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnull-dereference -Wstrict-prototypes
CFLAGS    = $(STD) $(WARN) -O2 -g -Iinclude
DBGFLAGS  = $(STD) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude

# Build directory
BUILD = build

# Library names + version
LIBNAME   = numtools
SO_MAJOR  = 1
SO_MINOR  = 0
SO_PATCH  = 0
SO_FULL   = $(BUILD)/lib$(LIBNAME).so.$(SO_MAJOR).$(SO_MINOR).$(SO_PATCH)
SO_SONAME = lib$(LIBNAME).so.$(SO_MAJOR)
SO_LINK   = $(BUILD)/lib$(LIBNAME).so
SO_VER    = $(BUILD)/$(SO_SONAME)
AR_LIB    = $(BUILD)/lib$(LIBNAME).a

OBJ       = $(BUILD)/numtools.o
OBJ_PIC   = $(BUILD)/numtools.pic.o

PREFIX   ?= /usr/local

.PHONY: all test debug clean install valgrind asm dirs example_static example_shared

all: dirs $(AR_LIB) $(SO_FULL) $(SO_VER) $(SO_LINK)

dirs:
	@mkdir -p $(BUILD)

$(OBJ): src/numtools.c include/numtools.h
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_PIC): src/numtools.c include/numtools.h
	$(CC) $(CFLAGS) -fPIC -c $< -o $@

$(AR_LIB): $(OBJ)
	$(AR) rcs $@ $<

$(SO_FULL): $(OBJ_PIC)
	$(CC) -shared -Wl,-soname,$(SO_SONAME) -o $@ $<

$(SO_VER): $(SO_FULL)
	ln -sf $(notdir $(SO_FULL)) $@

$(SO_LINK): $(SO_VER)
	ln -sf $(notdir $(SO_VER)) $@

# --- examples / tests ---

# Linking against static lib: just include the .a; result is self-contained.
example_static: examples/example.c $(AR_LIB)
	$(CC) $(CFLAGS) $< $(AR_LIB) -o $(BUILD)/example_static

# Linking against shared lib: -L, -l, and -Wl,-rpath so the binary finds
# the .so at runtime without setting LD_LIBRARY_PATH.
example_shared: examples/example.c all
	$(CC) $(CFLAGS) $< -L$(BUILD) -l$(LIBNAME) -Wl,-rpath,'$$ORIGIN' -o $(BUILD)/example_shared

# Unit tests: link statically so we don't need to mess with rpath here.
$(BUILD)/test_numtools: tests/test_numtools.c $(AR_LIB)
	$(CC) $(CFLAGS) $< $(AR_LIB) -o $@

test: $(BUILD)/test_numtools
	$(BUILD)/test_numtools

# --- install ---

install: all
	install -d $(PREFIX)/lib $(PREFIX)/include $(PREFIX)/lib/pkgconfig
	install -m 644 $(AR_LIB) $(PREFIX)/lib/
	install -m 755 $(SO_FULL) $(PREFIX)/lib/
	ln -sf $(notdir $(SO_FULL)) $(PREFIX)/lib/$(SO_SONAME)
	ln -sf $(SO_SONAME)         $(PREFIX)/lib/lib$(LIBNAME).so
	install -m 644 include/numtools.h $(PREFIX)/include/
	sed 's|@PREFIX@|$(PREFIX)|g' numtools.pc.in > $(BUILD)/numtools.pc
	install -m 644 $(BUILD)/numtools.pc $(PREFIX)/lib/pkgconfig/

# --- debug builds (sanitized) ---

debug: $(BUILD)/test_numtools.dbg

$(BUILD)/test_numtools.dbg: tests/test_numtools.c src/numtools.c
	$(CC) $(DBGFLAGS) $^ -o $@

# --- valgrind ---

valgrind: $(BUILD)/test_numtools
	valgrind --leak-check=full --error-exitcode=99 --errors-for-leak-kinds=all $(BUILD)/test_numtools

asm:
	$(CC) $(CFLAGS) -S -masm=intel src/numtools.c -o $(BUILD)/numtools.s

clean:
	rm -rf $(BUILD)
	rm -f core core.* vgcore.*
